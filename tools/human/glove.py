"""포지션별 글러브 모형을 만든다 (블렌더 배경 실행). tools/human/build.ps1 이 부른다.

  blender -b --factory-startup --python glove.py -- <J.json, 마네킹 fbx 또는 사람 모형 fbx(SKM_KbuHuman, 실제 손에 맞춤)> <참고 그림 png> <출력 폴더> [8방향 사진 폴더]

참고 그림: 글러브 5개(투수·포수·1루·내야·외야)를 윗줄은 손바닥 쪽, 아랫줄은 손등 쪽으로 찍은 한 장 (흰 바탕, 상표 없음).
만드는 법: 앞모습 윤곽 → 가장자리에서의 거리로 두툼하게 부풀림(둥근 테두리) → 그림의 어두운 홈을 살짝 파냄 →
손가락·엄지를 손바닥 쪽으로 굽혀 오목하게, 주머니를 누름 → 앞은 손바닥 그림, 뒤는 손등 그림을 입힌다.
글러브는 왼손 기본 자세 자리(몸 메시를 주면 실제 손, 아니면 hand_l 뼈)에 놓인 채로 내보낸다. 게임은 hand_l 뼈 기준으로 바꿔 붙이고,
왼손 투수는 좌우를 뒤집어 hand_r 에 붙인다. 글러브 낀 손의 손가락 뼈는 게임에서 숨긴다.
"""
import json
import math
import sys
from collections import deque

import bpy
import numpy as np
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:]
SRC, REF, OUT = ARGS[0], ARGS[1], ARGS[2]
PREVIEW = ARGS[3] if len(ARGS) > 3 else ""
# 포지션별 크기 배율: 더쇼 26 처럼 내야·투수 글러브는 손 길이의 약 1.3배(얼굴보다 조금 작게), 1루·외야는 조금 더 길게
SCALE = {"Pitcher": 1.0, "Catcher": 1.0, "First": 1.05, "Infield": 1.0, "Outfield": 1.05}
BELOW = 0.025  # 글러브 입구가 손목 접히는 자리보다 아래(팔 쪽)로 내려오는 길이 (세운 높이 0.27m 기준)

# 이름, (참고 그림 번호, 칸, 칸 수), 세운 높이(m), 테두리 둥근 반지름, 손가락 굽힘, 엄지 굽힘, 주머니 깊이
# 포수·1루 미트는 두 번째 그림: KBO 에서 많이 쓰는 모양 (포수는 일본식 둥글고 두툼한 미트, 1루는 길고 위가 넓은 미트)
KINDS = [
    ("Pitcher", (0, 0, 5), 0.27, 0.036, 4.3, 5.0, 0.022),
    ("Catcher", (1, 0, 2), 0.265, 0.052, 3.8, 4.6, 0.036),
    ("First", (1, 1, 2), 0.31, 0.042, 3.6, 4.3, 0.028),
    ("Infield", (0, 3, 5), 0.25, 0.034, 3.9, 4.6, 0.02),
    ("Outfield", (0, 4, 5), 0.30, 0.036, 4.4, 5.0, 0.026),
]


def active(o):
    for x in bpy.context.view_layer.objects:
        x.select_set(False)
    o.select_set(True)
    bpy.context.view_layer.objects.active = o


def joints():
    if SRC.endswith(".json"):
        return {k: Vector(v) for k, v in json.load(open(SRC)).items()}, None
    bpy.ops.import_scene.fbx(filepath=SRC)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    J = {b.name: arm.matrix_world @ b.head_local for b in arm.data.bones}
    body = next((o for o in bpy.data.objects if o.type == "MESH" and "hand_l" in o.vertex_groups), None)
    mesh_hand = measure(body, J) if body else None
    J = {k: v.copy() for k, v in J.items()}
    bpy.ops.wm.read_factory_settings(use_empty=True)   # 가져온 것을 모두 비운다
    return J, mesh_hand


def measure(body, J):
    """몸 메시에서 왼손(hand_l 가중치가 큰 꼭짓점)의 실제 손목·손가락·엄지 방향을 잰다.
    사람 몸은 팔 방향만 마네킹에 맞추고 길이는 사람 그대로라 손 뼈 자리와 실제 손이 다르다 (손목이 14cm 쯤 떨어짐)."""
    g = body.vertex_groups["hand_l"].index
    pts = []
    for v in body.data.vertices:
        if sum(x.weight for x in v.groups if x.group == g) > 0.5:
            pts.append(tuple(body.matrix_world @ v.co))
    P = np.array(pts)
    c = P.mean(0)
    _, _, vt = np.linalg.svd(P - c)
    f = vt[0] if (c - np.array(J["lowerarm_l"])) @ vt[0] > 0 else -vt[0]     # 팔꿈치에서 멀어지는 쪽이 손가락
    pr = (P - c) @ f
    wrist = P[pr < pr.min() + 0.012].mean(0)                                  # 손 가중치가 시작되는 띠 = 손목 접히는 자리
    sb = np.array(J["index_01_l"] - J["pinky_01_l"])
    s = vt[1] if vt[1] @ sb > 0 else -vt[1]                                   # 엄지 쪽은 손 뼈의 검지-새끼 방향과 같은 쪽
    print("KBU glove hand: wrist %s, length %.3f" % (np.round(wrist, 3), pr.max() - pr.min()), flush=True)
    return Vector(wrist), Vector(f), Vector(s)


bpy.ops.wm.read_factory_settings(use_empty=True)
J, MESH_HAND = joints()
# 손 좌표: f 손가락 쪽, s 엄지 쪽, n 손바닥이 보는 쪽 (왼손은 f × s = 손바닥)
if MESH_HAND:   # 몸 메시가 있으면 실제 손에 맞춘다 (게임은 손 뼈에 붙이므로 손 뼈와 함께 움직인다)
    H, F, S = MESH_HAND
else:           # 뼈 자리만 있으면 손 뼈 기준
    H = J["hand_l"]
    F = (J["middle_01_l"] - H).normalized()
    S = J["index_01_l"] - J["pinky_01_l"]
S = (S - S.dot(F) * F).normalized()
N = F.cross(S)
HAND = Matrix.Translation(H) @ Matrix((F, S, N)).transposed().to_4x4()

# ---------- 참고 그림 ----------
PICS = []
for path_ in REF.split(";"):   # 여러 장은 ; 로 잇는다
    img = bpy.data.images.load(path_)
    IW, IH = img.size
    PICS.append(np.array(img.pixels[:], dtype=np.float32).reshape(IH, IW, 4)[::-1, :, :3])   # 위에서부터


def cell(ref, row):
    """참고 그림의 한 칸: 윗줄 손바닥, 아랫줄 손등 (아래 번호 글자는 뺀다)"""
    pic, col, cols = PICS[ref[0]], ref[1], ref[2]
    IH, IW = pic.shape[:2]
    y0, y1 = ((0, int(IH * 0.47)), (int(IH * 0.5), int(IH * 0.97)))[row]
    return pic[y0:y1, int(col * IW / cols):int((col + 1) * IW / cols)].copy()


def flood(m, y, x, lab, cur):
    h, w = m.shape
    q, pts = deque([(y, x)]), []
    lab[y, x] = cur
    while q:
        a, b = q.popleft()
        pts.append((a, b))
        for da, db in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            u, v = a + da, b + db
            if 0 <= u < h and 0 <= v < w and m[u, v] and not lab[u, v]:
                lab[u, v] = cur
                q.append((u, v))
    return pts


def mask_of(c, holes=True):
    """holes: 흰 바탕이 보이는 그물 틈을 구멍으로 남긴다 (포수 미트는 흰 가죽이라 끈다)"""
    mx, mn = c.max(2), c.min(2)
    glove = (mx - mn > 0.12) | (mx < 0.35)          # 가죽은 채도가 높고 끈은 어둡다. 흰 바탕·옅은 그림자는 뺀다
    h, w = glove.shape
    lab = np.zeros((h, w), np.int32)
    best, cur = [], 0
    for y in range(h):
        for x in range(w):
            if glove[y, x] and not lab[y, x]:
                cur += 1
                pts = flood(glove, y, x, lab, cur)
                if len(pts) > len(best):
                    best = pts
    m = np.zeros((h, w), bool)
    for a, b in best:
        m[a, b] = True
    # 작은 구멍(가죽 반사)은 메우고, 큰 구멍(그물 사이)은 남긴다
    out = ~m
    lab = np.zeros((h, w), np.int32)
    cur = 0
    for y in range(h):
        for x in range(w):
            if out[y, x] and not lab[y, x]:
                cur += 1
                pts = flood(out, y, x, lab, cur)
                edge = any(a in (0, h - 1) or b in (0, w - 1) for a, b in pts)
                lum = np.array([c[a, b].mean() for a, b in pts[::7]]) if not edge else None
                if edge:
                    continue
                sat = np.array([c[a, b].max() - c[a, b].min() for a, b in pts[::7]])
                gap = lum.mean() > 0.8 and sat.mean() < 0.1     # 밝고 색이 없는 틈 = 그물 사이로 보이는 흰 바탕 (조금 그늘져도)
                if len(pts) < 0.0003 * h * w or not (gap if holes else lum.mean() >= 0.985):   # 가죽(그늘진 색)이나 아주 작은 반사는 메우고, 흰 바탕이 보이는 틈은 남긴다
                    for a, b in pts:
                        m[a, b] = True
    return m


def distance(m):
    """가장자리까지의 거리 (픽셀, 3-4 챔퍼)"""
    h, w = m.shape
    big = 1e9
    d = np.where(m, big, 0.0)
    for y in range(h):
        for x in range(w):
            if d[y, x]:
                v = d[y, x]
                if y > 0:
                    v = min(v, d[y - 1, x] + 3, d[y - 1, x - 1] + 4 if x > 0 else big, d[y - 1, x + 1] + 4 if x < w - 1 else big)
                if x > 0:
                    v = min(v, d[y, x - 1] + 3)
                d[y, x] = v
    for y in range(h - 1, -1, -1):
        for x in range(w - 1, -1, -1):
            if d[y, x]:
                v = d[y, x]
                if y < h - 1:
                    v = min(v, d[y + 1, x] + 3, d[y + 1, x - 1] + 4 if x > 0 else big, d[y + 1, x + 1] + 4 if x < w - 1 else big)
                if x < w - 1:
                    v = min(v, d[y, x + 1] + 3)
                d[y, x] = v
    return d / 3.0


def blur(a, r):
    k = np.ones(2 * r + 1) / (2 * r + 1)
    a = np.apply_along_axis(lambda v: np.convolve(np.pad(v, r, mode="edge"), k, "valid"), 0, a)
    return np.apply_along_axis(lambda v: np.convolve(np.pad(v, r, mode="edge"), k, "valid"), 1, a)


def fill_out(c, m, steps=120):
    """그림에서 글러브 밖(흰 바탕)을 가까운 가죽색으로 번지게 채운다 (가장자리에 흰색이 묻지 않게)"""
    c = c.copy()
    known = m.copy()
    for _ in range(3):   # 가장자리 3픽셀은 흰 바탕과 섞인 색이라 버리고 안쪽 색으로 채운다
        known &= np.roll(known, 1, 0) & np.roll(known, -1, 0) & np.roll(known, 1, 1) & np.roll(known, -1, 1)
    for _ in range(steps):
        acc = np.zeros_like(c)
        cnt = np.zeros(m.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            kk = np.roll(np.roll(known, dy, 0), dx, 1)
            acc += np.roll(np.roll(c, dy, 0), dx, 1) * kk[..., None]
            cnt += kk
        new = ~known & (cnt > 0)
        c[new] = acc[new] / cnt[new][:, None]
        known |= new
    return c


def contour(m):
    """바깥 윤곽을 한 바퀴 따라간 점들 (무어 이웃 따라가기). m 은 구멍을 메운 덩어리"""
    ys, xs = np.nonzero(m)
    k = np.argmin(ys * 100000 + xs)
    p0 = (int(ys[k]), int(xs[k]))
    dirs = [(0, 1), (1, 1), (1, 0), (1, -1), (0, -1), (-1, -1), (-1, 0), (-1, 1)]
    h, w = m.shape
    pts, cur, d = [p0], p0, 0
    for _ in range(h * w):
        for i in range(8):
            nd = (d + 6 + i) % 8
            y, x = cur[0] + dirs[nd][0], cur[1] + dirs[nd][1]
            if 0 <= y < h and 0 <= x < w and m[y, x]:
                cur, d = (y, x), nd
                break
        else:
            break
        if cur == p0:
            break
        pts.append(cur)
    return np.array(pts, np.float64)


def solid(m):
    """구멍을 모두 메운 덩어리"""
    h, w = m.shape
    out = np.zeros((h + 2, w + 2), bool)
    lab = np.zeros((h + 2, w + 2), np.int32)
    pad = np.ones((h + 2, w + 2), bool)
    pad[1:-1, 1:-1] = ~m
    for a, b in flood(pad, 0, 0, lab, 1):
        out[a, b] = True
    return ~out[1:-1, 1:-1]


def binding(width, hs, leather, cord, n_laces):
    """테두리 띠 그림: 말린 가죽 위를 끈 고리가 비스듬히 감는다 (가로 = 윤곽 한 바퀴, 세로 = 손바닥 쪽 → 옆 → 손등 쪽)"""
    yy, xx = np.mgrid[0:hs, 0:width].astype(np.float32)
    v = yy / (hs - 1)
    col = np.clip((xx[0] / width * len(leather)).astype(int), 0, len(leather) - 1)
    roll = 0.72 + 0.28 * np.sin(np.pi * v)                   # 가운데가 볼록한 테두리 빛
    t = xx / (width / n_laces) + (v - 0.5) * 0.7
    fr = t - np.floor(t)
    W = 0.46                                                 # 끈 폭 (고리 사이 간격의 비율)
    on = (fr < W) & (np.abs(v - 0.5) < 0.47)
    q = np.clip(fr / W, 0, 1)
    shade = 0.55 + 0.45 * np.sin(np.pi * q) ** 0.6          # 둥근 끈
    gap = (fr >= W) & (fr < W + 0.08) & (np.abs(v - 0.5) < 0.47)   # 끈 옆 그늘
    img = leather[col][None, :, :] * roll[..., None]
    img = np.where(gap[..., None], img * 0.62, img)
    img = np.where(on[..., None], cord[col][None, :, :] * shade[..., None] * (0.85 + 0.15 * roll[..., None]), img)
    return np.clip(img, 0, 1)


def bbox(m):
    ys, xs = np.nonzero(m)
    return xs.min(), xs.max(), ys.min(), ys.max()


def build(name, k, height, R, curl_f, curl_t, depth):
    front, back = cell(k, 0), cell(k, 1)
    web = name != "Catcher"
    mf, mb = mask_of(front, web), mask_of(back, web)
    st = 2                                         # 2픽셀마다 점 하나
    inside = mf[::st, ::st]
    gh, gw = inside.shape
    d = distance(inside) * st                      # 원래 픽셀 단위
    fx0, fx1, fy0, fy1 = bbox(mf)
    bx0, bx1, by0, by1 = bbox(mb)
    mpp = height / (fy1 - fy0)                     # 픽셀당 m
    low = mf[int(fy1 - (fy1 - fy0) * 0.35):fy1 + 1]
    xc = np.nonzero(low)[1].mean()                 # 아래쪽(손목) 가운데
    yy, xx = np.mgrid[0:gh, 0:gw] * st
    # 높이: 가장자리에서 반지름 R 의 둥근 테두리, 안쪽은 평평. 그림의 어두운 홈은 살짝 파낸다
    dm = np.minimum(d * mpp, R)
    prof = np.sqrt(np.clip(2 * R * dm - dm ** 2, 0, None))
    def groove_of(img):
        # 같은 색이 어두워진 선(가죽 주름·홈)만 판다. 색이 바뀌는 선(흰 가죽 위 파란 실밥)은 무늬라 파지 않는다
        lum = img.mean(2)
        g = np.clip(blur(lum, 4) - lum, 0, 0.3)
        ch = img - lum[:, :, None]
        cd = np.linalg.norm(ch - np.stack([blur(ch[:, :, k], 4) for k in range(3)], 2), axis=2)
        return blur(g * (1 - np.clip((cd - 0.03) * 8, 0, 1)), 1)
    groove_f = groove_of(front)[::st, ::st]
    # 뒤 그림을 앞 좌표로 (손등은 좌우가 뒤집혀 보인다)
    ub = bx0 + (fx1 - xx) / (fx1 - fx0) * (bx1 - bx0)
    vb = by0 + (yy - fy0) / (fy1 - fy0) * (by1 - by0)
    gb = groove_of(back)
    groove_b = gb[np.clip(vb.astype(int), 0, back.shape[0] - 1), np.clip(ub.astype(int), 0, back.shape[1] - 1)]
    hf = prof - dm / R * groove_f / 0.3 * 0.006
    hb = prof * 0.95 - dm / R * groove_b / 0.3 * 0.005
    hb += 0.02 * np.exp(-(((fy1 - yy) * mpp - 0.07 * height / 0.27) / (0.07 * height / 0.27)) ** 2) * (dm / R)   # 손등·손목 쪽은 손이 들어가 두툼하다
    # 손 좌표: 위 → f, 그림 오른쪽 → -s (손바닥 쪽에서 본 왼손은 엄지가 왼쪽)
    f = (fy1 - yy) * mpp - BELOW * height / 0.27
    s = -(xx - xc) * mpp
    # 오목하게: 손가락 쪽은 위로 갈수록, 엄지(+s) 쪽과 새끼 쪽은 바깥으로 갈수록 손바닥 쪽으로 굽는다
    half = (s[inside].max() - s[inside].min()) / 2
    bend = curl_f * np.clip(f - 0.09, 0, None) ** 2 + curl_t * np.clip(s - 0.02, 0, None) ** 2 + 0.8 * np.clip(-s - 0.03, 0, None) ** 2
    pc = (0.115 * height / 0.27, 0.005)
    pocket = depth * np.exp(-(((f - pc[0]) / (0.07 * height / 0.27)) ** 2 + ((s - pc[1]) / (0.05 * half / 0.1)) ** 2))
    mid = bend - pocket
    # 메시: 앞 점·뒤 점, 가장자리 점은 함께 쓴다
    full = inside.copy()                           # 대각선 이웃까지 모두 안쪽이어야 속 점이다 (아니면 앞·뒤 사이에 틈이 생긴다)
    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
        full &= np.roll(np.roll(inside, dy, 0), dx, 1)
    edge = inside & ~full
    idf = -np.ones((gh, gw), np.int64)
    idb = -np.ones((gh, gw), np.int64)
    th, tw = front.shape[0], front.shape[1]
    HS = 96                                        # 그림 아래 테두리 띠 높이
    Ht = th + HS
    C = contour(solid(inside))                     # 바깥 윤곽 (격자 좌표)
    seg = np.r_[0, np.cumsum(np.hypot(*np.diff(C, axis=0).T))] * st * mpp
    L = seg[-1] + np.hypot(*(C[0] - C[-1])) * st * mpp
    Rc = R * 0.38                                  # 옆에서 보이는 둥근 테두리 폭
    rim = inside & (dm < Rc * 2.8)
    ry, rx = np.nonzero(rim)
    near = np.zeros(len(ry), np.int64)
    gap = np.zeros(len(ry))
    for a in range(0, len(ry), 2000):
        dd = (ry[a:a + 2000, None] - C[None, :, 0]) ** 2 + (rx[a:a + 2000, None] - C[None, :, 1]) ** 2
        near[a:a + 2000] = dd.argmin(1)
        gap[a:a + 2000] = np.sqrt(dd.min(1)) * st * mpp
    rim_u = -np.ones((gh, gw))
    ok = gap < Rc * 1.3                            # 그물 구멍 가장자리는 그림 그대로
    rim_u[ry[ok], rx[ok]] = (seg[near[ok]] / L) * (1 - 1 / (2 * tw)) + 0.5 / (2 * tw)

    def rim_uv(y, x, side):
        k = min(dm[y, x] / Rc, 1.0)
        vv = 0.5 * (1 - k) if side == 0 else 0.5 + 0.5 * (1 - k) if side == 1 else 0.5
        return (rim_u[y, x], 1 - (th + vv * (HS - 1) + 0.5) / Ht)
    Wb = tw * 2
    sj = (np.arange(Wb) + 0.5) / Wb * L                    # 열마다 윤곽 위 길이 (m)
    k = np.clip(np.searchsorted(seg, sj), 1, len(C) - 1)
    t0 = ((sj - seg[k - 1]) / np.maximum(seg[k] - seg[k - 1], 1e-9))[:, None]
    P = (C[k - 1] * (1 - t0) + C[k] * t0) * st             # 윤곽 점 (원래 픽셀)
    tg = np.roll(C, -6, 0) - np.roll(C, 6, 0)
    nrm = np.stack([-tg[:, 1], tg[:, 0]], 1).astype(np.float64)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    probe = np.clip((C + nrm * 3).astype(int), 0, [gh - 1, gw - 1])
    nrm *= np.where(inside[probe[:, 0], probe[:, 1]], 1, -1)[:, None]   # 안쪽을 향하게
    for _ in range(10):
        nrm = (np.roll(nrm, 1, 0) + nrm + np.roll(nrm, -1, 0)) / 3
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    Nj = nrm[k - 1] * (1 - t0) + nrm[k] * t0
    Dpx = Rc / mpp
    # 손등 쪽은 손등 그림의 윤곽을 따로 따라간다 (앞뒤 윤곽이 조금 달라 앞 윤곽을 옮기면 안쪽 무늬를 집는다)
    mbs = mb[::st, ::st]
    Cb = contour(solid(mbs)).astype(np.float64)
    tgb = np.roll(Cb, -6, 0) - np.roll(Cb, 6, 0)
    nb = np.stack([-tgb[:, 1], tgb[:, 0]], 1)
    nb /= np.maximum(np.linalg.norm(nb, axis=1, keepdims=True), 1e-9)
    pr = np.clip((Cb + nb * 3).astype(int), 0, [mbs.shape[0] - 1, mbs.shape[1] - 1])
    nb *= np.where(mbs[pr[:, 0], pr[:, 1]], 1, -1)[:, None]
    for _ in range(10):
        nb = (np.roll(nb, 1, 0) + nb + np.roll(nb, -1, 0)) / 3
    nb /= np.maximum(np.linalg.norm(nb, axis=1, keepdims=True), 1e-9)
    Cb *= st
    bx = bx0 + (fx1 - P[:, 1]) / (fx1 - fx0) * (bx1 - bx0)
    by = by0 + (P[:, 0] - fy0) / (fy1 - fy0) * (by1 - by0)
    jb = np.zeros(len(P), np.int64)
    for a0 in range(0, len(P), 500):
        dd = (by[a0:a0 + 500, None] - Cb[None, :, 0]) ** 2 + (bx[a0:a0 + 500, None] - Cb[None, :, 1]) ** 2
        jb[a0:a0 + 500] = dd.argmin(1)
    Pb, Nb = Cb[jb], nb[jb]
    for _ in range(400):                                     # 가장 가까운 점이 건너뛰는 곳을 고르게
        Pb = (np.roll(Pb, 1, 0) + 2 * Pb + np.roll(Pb, -1, 0)) / 4
        Nb = (np.roll(Nb, 1, 0) + 2 * Nb + np.roll(Nb, -1, 0)) / 4
    Nb /= np.maximum(np.linalg.norm(Nb, axis=1, keepdims=True), 1e-9)
    Dpb = Dpx * (by1 - by0) / (fy1 - fy0)
    # 점마다 그림 주소 두 벌: UV = 앞·뒤 그림 그대로, UV2 = 테두리 띠. 색 비율(Col)로 둘을 부드럽게 섞는다 (가장자리 1 → 안쪽 0)
    # 손등 그림 자리: 상자 맞춤에 더해, 앞 윤곽이 손등 윤곽에 닿도록 휘는 양을 안쪽으로 부드럽게 퍼뜨린다 (바깥 번진 색을 집지 않게)
    Cg = np.round(C).astype(int)
    cy, cx = Cg[:, 0] * st, Cg[:, 1] * st
    abx = bx0 + (fx1 - cx) / (fx1 - fx0) * (bx1 - bx0)
    aby = by0 + (cy - fy0) / (fy1 - fy0) * (by1 - by0)
    jc = np.zeros(len(C), np.int64)
    for a0 in range(0, len(C), 500):
        dd = (aby[a0:a0 + 500, None] - Cb[None, :, 0]) ** 2 + (abx[a0:a0 + 500, None] - Cb[None, :, 1]) ** 2
        jc[a0:a0 + 500] = dd.argmin(1)
    fixed = np.zeros((gh, gw), bool)
    Dy = np.zeros((gh, gw))
    Dx = np.zeros((gh, gw))
    fixed[Cg[:, 0], Cg[:, 1]] = True
    Dy[Cg[:, 0], Cg[:, 1]] = Cb[jc, 0] - aby
    Dx[Cg[:, 0], Cg[:, 1]] = Cb[jc, 1] - abx
    insf = inside.astype(np.float64)
    for _ in range(600):
        for Dd in (Dy, Dx):
            sm_ = sum(np.roll(Dd * insf, sh_, ax) for sh_ in (1, -1) for ax in (0, 1))
            cnt = sum(np.roll(insf, sh_, ax) for sh_ in (1, -1) for ax in (0, 1))
            nv = np.where(cnt > 0, sm_ / np.maximum(cnt, 1), 0)
            Dd[:] = np.where(fixed, Dd, np.where(inside, nv, 0))
    ub = ub + Dx
    vb = vb + Dy
    verts, uv_of, uv_rim, wgt = [], [], [], []
    for y in range(gh):
        for x in range(gw):
            if not inside[y, x]:
                continue
            u_f = (xx[y, x] / tw * 0.5, 1 - yy[y, x] / Ht)
            u_b = (0.5 + ub[y, x] / back.shape[1] * 0.5, 1 - vb[y, x] / Ht)
            has = rim_u[y, x] >= 0
            w = 0.0
            if has:
                w = 1 - np.clip((dm[y, x] - Rc * 0.55) / (Rc * 0.9), 0, 1)
                w = float(w * w * (3 - 2 * w))
            r0 = rim_uv(y, x, 0) if has else (0.0, 0.0)
            r1 = rim_uv(y, x, 1) if has else (0.0, 0.0)
            if edge[y, x]:
                idf[y, x] = idb[y, x] = len(verts)
                verts.append((f[y, x], s[y, x], mid[y, x]))
                uv_of.append(u_f)
                uv_rim.append(rim_uv(y, x, 2) if has else r0)
                wgt.append(1.0 if has else 0.0)
            else:
                idf[y, x] = len(verts)
                verts.append((f[y, x], s[y, x], mid[y, x] + hf[y, x]))
                uv_of.append(u_f)
                uv_rim.append(r0)
                wgt.append(w)
                idb[y, x] = len(verts)
                verts.append((f[y, x], s[y, x], mid[y, x] - hb[y, x]))
                uv_of.append(u_b)
                uv_rim.append(r1)
                wgt.append(w)
    # 옆모습 그림(셋째 참고 그림)이 있으면 높이마다 두께·굽은 정도를 옆모습 윤곽에 맞춘다
    SIDE = {"Catcher": 0, "First": 1, "Pitcher": 2, "Infield": 3, "Outfield": 4}
    side_info = None
    if len(PICS) > 2:
        sp = PICS[2]
        IH, IW = sp.shape[:2]
        c = SIDE[name]
        sc_ = sp[:int(IH * 0.915), int(c * IW / 5):int((c + 1) * IW / 5)]
        ms = solid(mask_of(sc_))
        sx0, sx1, sy0, sy1 = bbox(ms)
        mps = height / (sy1 - sy0)
        V = np.array(verts)
        rowf = {}
        for y in range(gh):
            ids = [i for i in (list(idf[y][idf[y] >= 0]) + list(idb[y][idb[y] >= 0]))]
            if ids:
                rowf[y] = sorted(set(int(i) for i in ids))
        ys = sorted(rowf)
        cm, wm, ct, wt = [], [], [], []
        for y in ys:
            z = V[rowf[y], 2]
            f0 = V[rowf[y][0], 0]
            r = int(round(sy1 - (f0 + BELOW * height / 0.27) / mps))
            row = ms[np.clip(r, 0, ms.shape[0] - 1)]
            xs = np.nonzero(row)[0]
            if len(xs) < 2 or z.max() - z.min() < 1e-4:
                cm.append(np.nan); wm.append(np.nan); ct.append(np.nan); wt.append(np.nan)
                continue
            cm.append((z.max() + z.min()) / 2); wm.append(z.max() - z.min())
            ct.append((xs.max() + xs.min()) / 2 * mps); wt.append((xs.max() - xs.min()) * mps)
        cm, wm, ct, wt = (np.array(a) for a in (cm, wm, ct, wt))
        ok_ = ~np.isnan(ct)
        ok_ &= (np.nan_to_num(wm) > 0.35 * np.nanmax(wm)) & (np.nan_to_num(wt) > 0.35 * np.nanmax(wt))   # 끝쪽 얇은 줄은 믿지 않는다
        off_s = np.nanmean(cm[ok_]) - np.nanmean(ct[ok_])
        ct = ct + off_s                                           # 옆모습의 가운데를 모형 가운데에 맞춘다
        side_info = (sc_, ms, sy1, mps, off_s)
        sc = np.clip(wt / np.maximum(np.nan_to_num(wm), 1e-4), 0.7, 2.0)
        sh = ct - cm
        # 위아래로 크게 출렁이지 않게 3차 곡선으로 맞춘다 (옆모습의 웹 조각 같은 작은 튀어나옴은 따르지 않는다)
        idx = np.arange(len(ys), dtype=np.float64)
        cm_s = np.polyval(np.polyfit(idx[ok_], cm[ok_], 3), idx)
        for a in (sh, sc):                                        # 줄마다 값: 빈 줄은 이웃 값, 높이의 5% 정도로 고르게
            a[~ok_] = np.interp(idx[~ok_], idx[ok_], a[ok_])
            for _ in range(1500):
                a[1:-1] = (a[:-2] + a[1:-1] + a[2:]) / 3
        sc = np.clip(sc, 0.75, 1.8)
        for j, y in enumerate(ys):
            ii = rowf[y]
            z = V[ii, 2]
            V[ii, 2] = cm_s[j] + sh[j] + (z - cm_s[j]) * sc[j]   # 고른 가운데를 기준으로 (줄마다 흔들리지 않게)
        verts = [tuple(v) for v in V]
        print("KBU glove %s side fit scale %.2f~%.2f" % (name, sc.min(), sc.max()), flush=True)
    faces = []
    for y in range(gh - 1):
        for x in range(gw - 1):
            q = [(y, x), (y + 1, x), (y + 1, x + 1), (y, x + 1)]   # 이 순서가 손바닥(+n) 쪽을 본다
            if all(inside[a, b] for a, b in q):
                fr = [int(idf[a, b]) for a, b in q]
                bk = [int(idb[a, b]) for a, b in q]
                if len(set(fr)) == 4:
                    faces.append(fr)
                if len(set(bk)) == 4 and bk != fr:
                    faces.append(bk[::-1])
    me = bpy.data.meshes.new("SM_Glove" + name)
    me.from_pydata(verts, [], faces)
    me.validate()
    uvl = me.uv_layers.new(name="UV")
    uv2 = me.uv_layers.new(name="UV2")
    col = me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="POINT")
    for i, w in enumerate(wgt):
        col.data[i].color = (w, w, w, 1.0)
    for poly in me.polygons:
        vs = [me.loops[li].vertex_index for li in poly.loop_indices]
        us = [uv_rim[v] for v in vs]
        lo, hi = min(u[0] for u in us), max(u[0] for u in us)
        for li, v, u in zip(poly.loop_indices, vs, us):
            uvl.data[li].uv = uv_of[v]
            if hi - lo > 0.5 and u[0] < 0.25:      # 윤곽 이음매: 반복 주소라 1 을 더해도 같은 띠
                u = (u[0] + 1.0, u[1])
            uv2.data[li].uv = u
    ob = bpy.data.objects.new("SM_Glove" + name, me)
    bpy.context.scene.collection.objects.link(ob)
    active(ob)
    sm = ob.modifiers.new("smooth", "SMOOTH")       # 계단 모양 가장자리를 다듬는다
    sm.factor, sm.iterations = 0.5, 10
    bpy.ops.object.modifier_apply(modifier=sm.name)
    dec = ob.modifiers.new("dec", "DECIMATE")
    dec.ratio = min(1.0, 14000 / max(len(me.polygons), 1))
    bpy.ops.object.modifier_apply(modifier=dec.name)
    me = ob.data
    if side_info:
        simg, sm_, sy1_, mps_, off_ = side_info
        SH, SW = simg.shape[:2]
        uv3 = me.uv_layers.new(name="UV3")
        colA = me.color_attributes["Col"]
        has2 = np.zeros(len(me.vertices), bool)              # 테두리 띠 주소가 있는 점
        uv2l = me.uv_layers["UV2"]
        for poly in me.polygons:
            for li in poly.loop_indices:
                if abs(uv2l.data[li].uv[0]) + abs(uv2l.data[li].uv[1]) > 1e-6:
                    has2[me.loops[li].vertex_index] = True
        for v in me.vertices:
            g = float(np.clip((v.normal.y - 0.3) / 0.4, 0, 1))      # 엄지 쪽(+s)을 향한 정도
            c = colA.data[v.index].color
            r = c[0]
            if has2[v.index]:                                       # 앞·뒤 그림이 늘어지는 가파른 옆면은 테두리 띠로
                t = float(np.clip((0.55 - abs(v.normal.z)) / 0.35, 0, 1))
                r = max(r, t * t * (3 - 2 * t))
            colA.data[v.index].color = (r, g * g * (3 - 2 * g), 0.0, 1.0)
        for poly in me.polygons:
            for li in poly.loop_indices:
                co = me.vertices[me.loops[li].vertex_index].co
                row = sy1_ - (co.x + BELOW * height / 0.27) / mps_
                colx = (co.z - off_) / mps_
                uv3.data[li].uv = (colx / SW, 1 - row / SH)
        stex = bpy.data.images.new("T_Glove%sS" % name, SW, SH)
        sat = np.ones((SH, SW, 4), np.float32)
        sat[:, :, :3] = fill_out(simg, mask_of(simg, web) & sm_ if web else sm_)   # 그물 틈의 흰 바탕은 둘레 가죽색으로
        stex.pixels = sat[::-1].ravel()
        stex.filepath_raw = "%s/T_Glove%sS.png" % (OUT, name)
        stex.file_format = "PNG"
        stex.save()
    # 그림: 왼쪽 반 손바닥, 오른쪽 반 손등
    ff, bf = fill_out(front, mf), fill_out(back, mb)   # 가장자리 밖까지 가죽색으로 채운 그림 (흰 바탕이 섞이지 않게)
    atlas = np.ones((Ht, tw * 2, 4), np.float32)
    atlas[:th, :tw, :3] = ff
    bk = bf[:th]
    atlas[:bk.shape[0], tw:tw + bk.shape[1], :3] = bk[:, :tw]
    # 테두리 색은 윤곽 자리마다 그림에서: 손등 쪽 가장자리 = 가죽, 손바닥 쪽 가장자리의 조금 어두운 색 = 끈
    # 테두리 띠: 그림의 가장자리 띠(가장자리에서 안쪽으로 Rc)를 윤곽을 따라 펼친다. 손바닥 쪽 절반 = 앞 그림, 손등 쪽 절반 = 뒤 그림
    # 띠 안쪽 끝이 앞·뒤 그림의 그 자리와 같아서 이음매가 없다
    rows = []
    for r in range(HS):
        vv = (r + 0.5) / HS
        depth = (0.5 - vv) / 0.5 * Dpx if vv < 0.5 else (vv - 0.5) / 0.5 * Dpx
        Q = P + Nj * depth                                  # (y, x) 앞 그림 픽셀
        if vv < 0.5:
            yv, xv = Q[:, 0], Q[:, 1]
            src = ff
        else:
            Qb = Pb + Nb * (vv - 0.5) / 0.5 * Dpb
            yv, xv = Qb[:, 0], Qb[:, 1]
            src = bf
        rows.append(src[np.clip(yv.astype(int), 0, src.shape[0] - 1), np.clip(xv.astype(int), 0, src.shape[1] - 1)])
    atlas[th:, :, :3] = np.array(rows)
    tex = bpy.data.images.new("T_Glove" + name, tw * 2, Ht)
    tex.pixels = atlas[::-1].ravel()
    tex.filepath_raw = "%s/T_Glove%s.png" % (OUT, name)
    tex.file_format = "PNG"
    tex.save()
    mat = bpy.data.materials.new("M_Glove" + name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    mixn = nt.nodes.new("ShaderNodeMix")
    mixn.data_type = "RGBA"
    for ch, uvname in ((6, "UV"), (7, "UV2")):
        tn = nt.nodes.new("ShaderNodeTexImage")
        tn.image = tex
        tn.extension = "REPEAT"
        um = nt.nodes.new("ShaderNodeUVMap")
        um.uv_map = uvname
        nt.links.new(um.outputs["UV"], tn.inputs["Vector"])
        nt.links.new(tn.outputs["Color"], mixn.inputs[ch])
    ca = nt.nodes.new("ShaderNodeVertexColor")
    ca.layer_name = "Col"
    sep = nt.nodes.new("ShaderNodeSeparateColor")         # Col.R = 테두리 띠 비율, Col.G = 옆모습 그림 비율
    nt.links.new(ca.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Red"], mixn.inputs["Factor"])
    nt.links.new(mixn.outputs[2], bsdf.inputs["Base Color"])
    if side_info:
        mix2 = nt.nodes.new("ShaderNodeMix")
        mix2.data_type = "RGBA"
        ts = nt.nodes.new("ShaderNodeTexImage")
        ts.image = stex
        ts.extension = "EXTEND"
        um3 = nt.nodes.new("ShaderNodeUVMap")
        um3.uv_map = "UV3"
        nt.links.new(um3.outputs["UV"], ts.inputs["Vector"])
        nt.links.new(sep.outputs["Green"], mix2.inputs["Factor"])
        nt.links.new(mixn.outputs[2], mix2.inputs[6])
        nt.links.new(ts.outputs["Color"], mix2.inputs[7])
        nt.links.new(mix2.outputs[2], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.5
    me.materials.append(mat)
    ob.matrix_world = HAND @ Matrix.Scale(SCALE[name], 4)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.shade_smooth()
    print("KBU glove %s faces %d mpp %.5f" % (name, len(ob.data.polygons), mpp), flush=True)
    return ob


made = [build(*k) for k in KINDS]


MX = Matrix.Scale(-1, 4, Vector((1, 0, 0)))     # 몸의 좌우 (x) 뒤집기


def mirrored(ob):
    """좌투용: 오른손에 끼는 좌우 반전 글러브 (SM_Glove<이름>L)"""
    me = ob.data.copy()
    me.transform(MX)
    me.flip_normals()
    m = bpy.data.objects.new(ob.name + "L", me)
    me.name = m.name
    bpy.context.scene.collection.objects.link(m)
    return m


made += [mirrored(ob) for ob in made if ob.name[8:] in ("Pitcher", "First", "Outfield")]


def turntable(folder):
    """글러브마다 한 장: 손가락을 위로 세워 45도씩 8방향 (0도 = 손바닥이 정면, 180도 = 손등)"""
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"     # 서버에 GPU 가 없어 화면 그리기 엔진은 못 쓴다
    sc.cycles.samples, sc.cycles.device = 32, "CPU"
    sc.render.resolution_x, sc.render.resolution_y = 3200, 480
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs["Color"].default_value = (1, 1, 1, 1)
    sc.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.7
    for e, rot in ((2.5, (0.6, -0.5, 0.3)), (1.0, (-0.4, 0.9, 0))):
        sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        sun.data.energy = e
        sun.rotation_euler = rot
        sc.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 3.2
    cam.location = (0, -5 * math.sin(0.25), 5 * math.cos(0.25))   # 약간 위에서
    cam.rotation_euler = (0.25, 0, 0)
    ctr = HAND @ Vector((0.11, 0.0, 0.0))
    base = Matrix((F.cross(N), F, N)).to_4x4()   # 손가락 → 위(y), 손바닥 → 카메라(z), 엄지 → 왼쪽
    for ob in made:
        ob.hide_render = True
    for ob in made:
        copies = []
        for k in range(8):
            c = ob.copy()
            sc.collection.objects.link(c)
            c.hide_render = False
            spin = Matrix.Rotation(math.radians(45 * k), 4, "Y")
            flip = ob.name.endswith("L")                # 오른손용은 거울에 비친 모습으로 같은 방향에서 본다
            c.matrix_world = Matrix.Translation(Vector((-1.4 + 0.4 * k, 0, 0))) @ spin @ (MX @ base @ MX @ Matrix.Translation(-(MX @ ctr)) if flip else base @ Matrix.Translation(-ctr))
            copies.append(c)
        sc.render.filepath = "%s/%s.png" % (folder, ob.name)
        bpy.ops.render.render(write_still=True)
        for c in copies:
            bpy.data.objects.remove(c)
    for ob in made:
        ob.hide_render = False


if PREVIEW:
    turntable(PREVIEW)

# 언리얼은 센티미터: 사람 모형과 같은 방식으로 100배 키워 하나씩 내보낸다
bpy.context.scene.unit_settings.scale_length = 0.01
# 기준점(원점)은 손목: 게임이 선수 체격대로 늘려도 글러브가 손목에서 밀리지 않는다 (KbuDirector.cpp 의 Wrist 와 같은 자리)
for ob in made:
    flip = Vector((-1 if ob.name.endswith("L") else 1, 1, 1))
    ob.data.transform(Matrix.Translation(-Vector((H.x * flip.x, H.y, H.z))))
    active(ob)
    ob.scale = (100, 100, 100)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bpy.ops.export_scene.fbx(filepath=OUT + "/" + ob.name + ".fbx", use_selection=True, object_types={"MESH"},
                             mesh_smooth_type="FACE", apply_scale_options="FBX_SCALE_NONE", global_scale=1.0,
                             path_mode="STRIP")
print("KBU glove done")

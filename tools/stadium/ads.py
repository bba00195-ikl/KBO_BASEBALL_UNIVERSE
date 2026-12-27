"""구장별 로컬 광고와 깃발. 좌표는 m, 그림의 원점은 왼쪽 위."""
import json
import math
from pathlib import Path

import kit


def face(mesh, key, image, points, uv):
    kit.COL[key] = "FFFFFF"
    if not hasattr(mesh, "art_uv"):
        mesh.art_uv, mesh.art_images = {}, {}
    mesh.art_images[key] = str(image)
    start = len(mesh.v)
    mesh.quad(*points, key)
    mesh.art_uv.update(enumerate(uv, start))


class Ads:
    def __init__(self, park):
        path = Path(__file__).with_name(park.lower() + "_ads.json")
        self.image = path.with_suffix(".png")
        self.tiles = {}
        if path.exists() and self.image.exists():
            data = json.loads(path.read_bytes())
            self.size, self.tiles = data["size"], data["tiles"]

    def __bool__(self):
        return bool(self.tiles)

    def wall(self, mesh, name, path, bottom, top, glow=False):
        """정면에서 왼쪽부터 잰 꺾은선. 각 면의 실제 길이에 비례해 그림을 나눈다."""
        if name not in self.tiles:
            return False
        lengths = [math.dist(a, b) for a, b in zip(path, path[1:])]
        total, start = sum(lengths), 0
        for a, b, length in zip(path, path[1:], lengths):
            if length:
                self._draw(mesh, name, [(*a, bottom), (*a, top), (*b, top), (*b, bottom)],
                           glow, start / total, (start + length) / total)
                start += length
        return total > 0

    def panel(self, mesh, name, center, normal, height, width=None, glow=False):
        if name not in self.tiles:
            return False
        x, y, z = center
        w = width or height * self.tiles[name]["ratio"]
        dx, dy = math.sin(normal) * w / 2, -math.cos(normal) * w / 2
        return self.wall(mesh, name, [(x-dx, y-dy), (x+dx, y+dy)], z-height/2, z+height/2, glow)

    def ground(self, mesh, name, center, yaw, height, width=None, glow=False):
        if name not in self.tiles:
            return False
        x, y, z = center
        c, s = math.cos(yaw), math.sin(yaw)
        w, h = (width or height * self.tiles[name]["ratio"]) / 2, height / 2
        points = [(x+c*u-s*v, y+s*u+c*v, z) for u, v in ((-h,-w),(h,-w),(h,w),(-h,w))]
        self._draw(mesh, name, points, glow)
        return True

    def _draw(self, mesh, name, points, glow, lo=0, hi=1):
        tile = self.tiles[name]
        x, y, w, h = tile["rect"]
        W, H = self.size
        key = "parkglow" if glow or tile.get("glow") else "parkads"
        face(mesh, key, self.image, points, [((x+w*u)/W, 1-(y+h*v)/H)
                                           for u, v in ((lo,1),(lo,0),(hi,0),(hi,1))])


def paint_korea(rows, cols):
    """태극기. 국기법 시행령의 비율대로: 지름은 세로의 절반, 괘는 대각선 위"""
    import numpy as np
    y, x = np.mgrid[0:rows, 0:cols]
    x, y = (x + 0.5) / (rows / 2) - 1.5, 1.0 - (y + 0.5) / (rows / 2)               # 세로 2, 가로 3, 위가 +y
    out = np.zeros((rows, cols), int)
    t = math.atan2(2, 3)
    u, v = x * math.cos(t) - y * math.sin(t), x * math.sin(t) + y * math.cos(t)   # u: 왼쪽 위에서 오른쪽 아래로
    red = ((v > 0) | (np.hypot(u + 0.25, v) < 0.25)) & ~(np.hypot(u - 0.25, v) < 0.25)
    disc = np.hypot(x, y) < 0.5
    out[disc & red], out[disc & ~red] = 1, 2
    for sx, sy, bars in ((-1, 1, (1, 1, 1)), (1, 1, (0, 1, 0)), (-1, -1, (1, 0, 1)), (1, -1, (0, 0, 0))):   # 건, 감, 리, 곤 (가운데에서 바깥으로)
        p, q = x * sx * math.cos(t) + y * sy * math.sin(t), -x * sx * math.sin(t) + y * sy * math.cos(t)
        for k, whole in enumerate(bars):
            bar = (np.abs(p - (0.75 + 1 / 24 + k / 8)) < 1 / 24) & (np.abs(q) < 0.25)
            out[bar & (bool(whole) | (np.abs(q) > 1 / 48))] = 3
    return np.array([[255,255,255], [205,46,58], [0,71,160], [0,0,0]], dtype=np.uint8)[out]


def flags(shell, field, park, output, poles, width=3, yaw=0, metal="steel"):
    """각 항목은 (받침 중심, 깃대 높이, 종류, 바탕색). 태극기 외에는 로컬 그림에서 읽는다."""
    import bpy
    import numpy as np
    path = Path(__file__).with_name(park.lower() + "_ads_flags.png")
    source = None
    if path.exists():
        im = bpy.data.images.load(str(path))
        im.colorspace_settings.name = "Non-Color"
        source = np.empty(im.size[0]*im.size[1]*4, np.float32)
        im.pixels.foreach_get(source)
        source = source.reshape(im.size[1], im.size[0], 4)[::-1]
    rows, cols = 640, 960
    H = 1 << (680*len(poles)-1).bit_length()
    atlas = np.ones((H, 1024, 4), np.float32)
    dest = Path(output) / ("ParkFlags_" + park + ".png")
    dest.parent.mkdir(parents=True, exist_ok=True)
    c, s = math.cos(yaw), math.sin(yaw)
    for i, ((x,y,z), height, kind, color) in enumerate(poles):
        art = np.empty((rows, cols, 3), np.float32)
        art[:] = [int(color[k:k+2], 16)/255 for k in (0,2,4)]
        if kind == "korea":
            art[:] = paint_korea(rows, cols)/255
        elif source is not None and isinstance(kind, int) and 0 <= kind < len(source)//rows:
            pic = source[kind*rows:(kind+1)*rows]
            art[:] = pic[:,:,:3]*pic[:,:,3:] + art*(1-pic[:,:,3:])
        atlas[680*i:680*(i+1),:,:3] = np.pad(art, ((20,20),(32,32),(0,0)), mode="edge")
        top = z + height
        shell.box((x,y,z+.08), (.46,.46,.20), yaw, metal)
        shell.beam((x,y,z), (x,y,top), .14, metal)
        shell.box((x,y,top), (.22,.22,.22), yaw, metal)

        def node(u, v):
            phase = 8*u + .85*v + .44*i
            dx = width*u*(.08*math.sin(phase) + .018*math.sin(2.2*phase))
            dy = .055 + (width-.055)*u
            dz = width*(-2*v/3 - .09*u**1.6 + .03*u*math.cos(phase+.5*v))
            return x+c*dx-s*dy, y+s*dx+c*dy, top-.23+dz

        for r in range(12):
            for k in range(42):
                grid = [(a/42,b/12) for a,b in ((k,r),(k+1,r),(k+1,r+1),(k,r+1))]
                face(field, "parkflags", dest, [node(*p) for p in grid],
                     [((32+cols*u)/1024, 1-(20+680*i+rows*v)/H) for u,v in grid])
    im = bpy.data.images.new("ParkFlags", 1024, H, alpha=False)
    im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(atlas[::-1].ravel())
    im.filepath_raw, im.file_format = str(dest), "PNG"
    im.save()

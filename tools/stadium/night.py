"""세 구장 공용 야간 모형. 낮의 면과 난수열은 그대로 둔다."""
import math
import random
from collections import defaultdict
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from kit import COL, Mesh

COL.update(nwinw="F4F5FF", nwiny="FFE1AC", nwinc="BAD8FF", nsteel="424957",
           nstreet="FFD9A0", npoola="5A4A34", npoolb="3A332A", npoolc="26241F",
           nhead="FFF4DC", ntail="FF2A1C", ngate="FFE6BE", nred="FF2010")


def pool(mesh, x, y, z, r, slope=(0, 0)):
    def ring(radius):
        for i in range(8):
            u, v = radius*math.cos(i*math.pi/4), radius*math.sin(i*math.pi/4)
            yield x+u, y+v, z+.078+u*slope[0]+v*slope[1]
    inner = list(ring(r*.36))
    for i in range(0, 8, 2):
        mesh.quad((x, y, z+.078), inner[i], inner[i+1], inner[(i+2)%8], "npoola")
    for k, color in ((.67, "npoolb"), (1, "npoolc")):
        outer = list(ring(r*k))
        for i in range(8):
            mesh.quad(inner[i-1], outer[i-1], outer[i], inner[i], color)
        inner = outer


class Layout:
    def __init__(self, center):
        self.center = center
        self.roads, self.plaza, self.gates, self.roofs = [], [], [], []
        self.bands = set()
        self.blocks_start = math.inf
        self.cars_start = self.cars_end = 0

    def parking(self, x, end, y0, y1, z):
        n = max(1, round((y1-y0)/30))
        while x < end:
            for i in range(n):
                self.plaza.append((x, y0+(i+.5)*(y1-y0)/n, z))
            x += 23

    def road(self, key, a, b, width, z, ground=None):
        self.roads.append((key, a, b, width, z, ground))

    def windows(self, city, mesh):
        rng = random.Random(202612)
        total = lit = 0
        for i, slot in enumerate(city.m):
            color = city.slots[slot]
            if color not in ("window", "glasswall", "langlass", "langlassb", "swglass", "swglassb"):
                continue
            if self.cars_start <= i < self.cars_end:
                continue
            if i >= self.blocks_start and i not in self.bands:
                # 큰 유리 상자에는 층별 창띠가 있다. 곡면 유리탑만 따로 분할.
                if color != "glasswall" or city.v[city.f[i][0]][1] > -2500:
                    continue
            a,b,c,d = [Vector(city.v[j]) for j in city.f[i]]
            if a.z > d.z:
                a,b,c,d = c,d,a,b
            w, h = (b-a).length, d.z-a.z
            if w < 1 or h < .8 or abs(a.z-b.z) > .01 or abs(c.z-d.z) > .01:
                continue
            far = min(1, math.hypot(a.x-self.center, a.y)/1450)
            cols = max(1, round(w/(3.4+1.6*far)), math.ceil(w/5))
            rows = max(1, round(h/3.5))
            # 기존 층별 창띠가 이미 벽보다 돌출된 만큼 뺀다.
            inset = 0
            if i in self.bands:
                inset = .125
            elif color == "langlass" and abs(h-1.4) < .01:
                inset = .06
            elif color == "swglass" and abs(h-1.65) < .01:
                inset = .08
            offset = (b-a).cross(d-a).normalized() * (.2-inset)

            def point(u, v):
                return tuple(a.lerp(b,u).lerp(d.lerp(c,u),v)+offset)

            for row in range(rows):
                total += cols
                for j in range(cols):
                    if rng.random() > .447-.093*far:
                        continue
                    lit += 1
                    margin = .17-.09*far
                    u,v = (j+margin)/cols, (j+1-margin)/cols
                    lo,hi = (row+.10)/rows, (row+.90)/rows
                    mesh.quad(point(u,lo), point(v,lo), point(v,hi), point(u,hi),
                              "nwin"+rng.choice("wwwyyyyycc"))
        print("WINDOWS", lit, total, lit/total, flush=True)

    def build(self, city, shell, trees):
        mesh = Mesh(city.name.removesuffix("City")+"Night")
        self.windows(city, mesh)
        for x,y,z in self.roofs:
            mesh.box((x,y,z+.42), (.72,.72,.84), 0, "nred")

        obstacles = [BVHTree.FromPolygons(m.v, m.f) for m in (city, shell)]
        grid = defaultdict(list)
        for t in trees:
            x,y = t[:2]
            grid[x//10,y//10].append((x,y,2.3*t[2 if len(t)==3 else 3]))

        def lamp(x,y,z,r=4,slope=(0,0)):
            if math.hypot(x-self.center,y) + r > 700:
                return False
            for i in (-1,0,1):
                for j in (-1,0,1):
                    for u,v,radius in grid.get((x//10+i,y//10+j), ()):
                        if math.hypot(x-u,y-v) < radius+.5:
                            return False
            if any(tree.ray_cast((x+u,y+v,z+.18),(0,0,1),6.3)[0] is not None
                   for tree in obstacles for u,v in ((0,0),(.27,0),(-.27,0),(0,.27),(0,-.27))):
                return False
            mesh.beam((x,y,z),(x,y,z+6.2),.14,"nsteel")
            mesh.box((x,y,z+6.28),(.69,.69,.28),0,"nstreet")
            pool(mesh,x,y,z,r,slope)
            grid[x//10,y//10].append((x,y,6))
            return True

        for (x,y,z),angle,door in self.gates:
            dx,dy = math.cos(angle),math.sin(angle)
            mesh.box((x,y,z),(.16,6 if door else 1.9,.18),angle,"ngate")
            pool(mesh,x+3*dx,y+3*dy,.055,3 if door else 2.25)
            if door:
                u,v = x+3*dx,y+3*dy
                grid[u//10,v//10].append((u,v,6.5))
        for p in self.plaza:
            lamp(*p,3.4)
        run = defaultdict(float)
        for key,a,b,width,base,ground in self.roads:
            length = math.dist(a,b)
            start = run[key]
            run[key] += length
            if math.hypot(a[0]-self.center,a[1]) > 720+length:
                continue
            dx,dy = (b[0]-a[0])/length,(b[1]-a[1])/length

            def pos(u,v):
                x,y = a[0]+dx*u-dy*v,a[1]+dy*u+dx*v
                return x,y,base+(ground(x,y) if ground else 0)

            for j in range(math.ceil((start-15)/32), math.ceil((run[key]-15)/32)):
                u = j*32+15-start
                for side in (1,-1):
                    v = side*(width/2-.65)
                    x,y,z = pos(u,v)
                    slope = (0,0)
                    if ground:
                        # 수원은 25m 구간마다 양쪽 가장자리의 높이를 따로 보간한다.
                        lo = int(u/25)*25
                        hi = min(length,lo+25)
                        left, right = -width/2, width/2
                        edge = right if (u-lo)/(hi-lo) < v/width+.5 else left
                        cross = lo if edge == right else hi
                        du = (pos(hi,edge)[2]-pos(lo,edge)[2])/(hi-lo)
                        dv = (pos(cross,right)[2]-pos(cross,left)[2])/width
                        slope = (du*dx-dv*dy,du*dy+dv*dx)
                        z = pos(cross,edge)[2]+du*(u-cross)+dv*(v-edge)
                    if lamp(x,y,z,min(4.4,width*.53),slope):
                        break
            if width < 10:
                continue
            for side in (-1,1):
                phase = 17 if side==1 else 39
                for j in range(math.ceil((start-phase)/53), math.ceil((run[key]-phase)/53)):
                    u = j*53+phase-start
                    if not 2 < u < length-2 or math.hypot(pos(u,0)[0]-self.center,pos(u,0)[1])>700:
                        continue
                    for end,col in ((1,"nhead"),(-1,"ntail")):
                        for off in (-.72,.72):
                            x,y,z = pos(u+side*end*2,side*width*.22+off)
                            mesh.box((x,y,z+.72),(.16,.44,.25),math.atan2(dy,dx),col)
        print(mesh.name, len(mesh.f)*2, {s:mesh.m.count(i) for i,s in enumerate(mesh.slots)},flush=True)
        assert len(mesh.f)*2 <= 250000
        return mesh

"""잠실 주변. © OpenStreetMap contributors (ODbL), 서울시 가로수 위치정보 2026."""
import json
import math
import random
from pathlib import Path

from mathutils import Vector
from mathutils.geometry import tessellate_polygon


class Grid:
    def __init__(self):
        self.cells = {}

    def add(self, points, margin, item):
        def span(v):
            return range(math.floor((min(v)-margin)/32), math.floor((max(v)+margin)/32)+1)
        xs, ys = zip(*points)
        for x in span(xs):
            for y in span(ys):
                self.cells.setdefault((x, y), []).append(item)

    def near(self, x, y):
        return self.cells.get((x//32, y//32), ())


def inside(x, y, p):
    return sum((a[1] > y) != (b[1] > y) and x < a[0]+(y-a[1])*(b[0]-a[0])/(b[1]-a[1])
               for a, b in zip(p, p[1:]+p[:1])) % 2


def dist(x, y, a, b):
    u, v = b[0]-a[0], b[1]-a[1]
    t = max(0, min(1, ((x-a[0])*u+(y-a[1])*v)/max(.001, u*u+v*v)))
    return math.hypot(x-a[0]-t*u, y-a[1]-t*v)


def sky(u,v):
    """정사사진 top_sky.jpg의 픽셀 → 홈 원점 m. 보정한 방위각 196.10도."""
    a = math.radians(196.10)
    e,n = (u-477)*.330,(359-v)*.330
    return e*math.sin(a)+n*math.cos(a), e*math.cos(a)-n*math.sin(a)


def build(city, colors, night):
    data = json.loads(Path(__file__).with_name("jamsil_map.json").read_text(encoding="utf8"))
    colors.update(jsbank="789459", jspark="69834B", jspitch="478060", jsroof="929B9F",
                  jssite="BAA58C", jsblue="486C8B", jsstreet="50555B", jsplaza="98938C")
    rng = random.Random(526)
    roads, blocks, water, planted = Grid(), Grid(), Grid(), Grid()
    trees = []

    def fill(p, z, col):
        for tri in tessellate_polygon([[Vector((*q, 0)) for q in p]]):
            a, b, c = [p[i] for i in tri]
            cross = (b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1])
            if abs(cross) < .0001:
                continue
            if cross < 0:
                b, c = c, b
            n = len(city.v)
            city.v.extend([(*q, z) for q in (a, b, c)])
            city.f.append((n, n+1, n+2))
            if col not in city.slots:
                city.slots.append(col)
            city.m.append(city.slots.index(col))

    def strip(a, b, w, z, col, off=0, end=None):
        l = math.dist(a, b)
        if l < .01:
            return
        u, v = (a[1]-b[1])/l, (b[0]-a[0])/l
        def edge(p, d, h):
            return (p[0]+u*(off+d), p[1]+v*(off+d), h)
        h = z if end is None else end
        city.quad(edge(a,-w/2,z), edge(b,-w/2,h), edge(b,w/2,h), edge(a,w/2,z), col)

    # 지면은 경기장 안쪽 잔디보다 낮게. 광장만 별도 포장
    fill([(-3400,-3400),(3400,-3400),(3400,3400),(-3400,3400)], -.035, "paving")
    fill([sky(*q) for q in [(131,80),(748,82),(909,774),(556,823),(129,753)]], -.015, "jsplaza")
    gardens = []
    layers = dict(construction="jssite", park="jspark", recreation_ground="jspark", grass="jsbank",
                  garden="jsbank", grassland="jsbank", forest="lawn", wood="lawn", scrub="lawn",
                  track="track", pitch="jspitch", playground="dirt", swimming_pool="water", water="water")
    for area_id,area in enumerate(data["areas"]):
        kind, p = area["k"], area["p"][:-1]
        if not area["closed"] or kind not in layers or len(p)<3:
            continue
        if kind == "pitch" and all(math.hypot(x-43.6,y)<100 for x,y in p):
            continue
        if area["n"] == "탄천":
            # 삼성교 옆 물 윤곽의 좁은 홈에는 잔디 대신 석축 색을 덧댄다.
            lip = [q for q in p if 270<q[0]<314 and 190<=q[1]<261]
            if len(lip)==5:
                fill(lip,.058,"step")
        if area["n"] == "한강":
            # 지도 끝의 긴 대각선 대신 양쪽 강둑의 접선 방향으로 연장
            i = next(i for i, (a,b) in enumerate(zip(p,p[1:])) if a[1]<0 and math.dist(a,b)>350)
            def extend(pt,offsets):
                return [(pt[0]+dx,pt[1]+dy) for dx,dy in offsets]
            p[i+1:i+2] = (extend(p[i],[(-115,-276),(-315,-616),(-615,-1076),(-1295,-1766),(-1385,-2346)])+
                          extend(p[i+2],[(-1154,-1814),(-594,-854),(-244,-344)]))
            p.extend([(p[-1][0]-92,3300),(p[0][0]-177,3300)])
        z = .006 + .005*list(layers).index(kind)+area_id*.000015
        fill(p,z,"jscreek" if area["n"]=="탄천" else layers[kind])
        if kind == "water":
            water.add(p, 0, p)
        if kind in ("park","garden","wood","forest","scrub"):
            gardens.append((p,kind))
        if kind == "pitch":
            for a,b in zip(p,p[1:]+p[:1]):
                strip(a,b,.12,z+.005,"lane")

    def street(x,y,z):
        night.box((x,y,z+3.1),(.11,.11,6.2),0,"steel")
        night.box((x,y,z+6.2),(.52,.52,.24),0,"jstreet")
        for r,c in ((4,"jrim"),(2.4,"jpool")):
            for i in range(0,10,2):
                def edge(j):
                    return x+r*math.cos(j*math.pi/5), y+r*math.sin(j*math.pi/5), z+.065-r*.006
                night.quad((x,y,z+.065-r*.006),edge(i),edge(i+1),edge(i+2),c)

    for i in range(24):
        street(43.6+110*math.cos(i*math.pi/12),110*math.sin(i*math.pi/12),.02)

    lights = random.Random(5261)  # 낮의 나무와 차량 난수열은 건드리지 않는다

    def block(p, base, h, col, windows=0, roof="jsroof", apt=False):
        hot = [not apt and lights.random()<.21 for _ in range(windows)]
        if h>70 and base==0:
            x,y = p[0]
            night.box((x,y,h+.55),(.65,.65,.8),0,"jred")
            a,b = max(zip(p,p[1:]+p[:1]),key=lambda pair: math.dist(*pair))
            night.beam((*(.65*u+.35*v for u,v in zip(a,b)),h+.5),
                       (*(.35*u+.65*v for u,v in zip(a,b)),h+.5),.72,lights.choice(("jwhite","jblue")))
        if sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(p,p[1:]+p[:1])) < 0:
            p = p[::-1]
        fill(p,h,roof)
        for a,b in zip(p,p[1:]+p[:1]):
            length = math.dist(a,b)
            if length < .05:
                continue
            city.quad((*a,base),(*b,base),(*b,h),(*a,h),col)
            if length>6:
                dx, dy = b[0]-a[0], b[1]-a[1]
                def point(t,z,offset=.09):
                    return (a[0]+dx*t+offset*dy/length,a[1]+dy*t-offset*dx/length,z)
                far = math.hypot(*a)>=940
                if far or not windows:
                    # 먼 건물의 긴 창띠 전체가 빛나지 않도록 작은 창만 따로 둔다.
                    for _ in range(min(5,int(length*h/500)+int(lights.random()<.42))):
                        t,z = lights.uniform(.2,.8), lights.uniform(.28,.88)*(h-base)+base
                        w = min(.13,1.1/length)
                        night.quad(*(point(u,v,.22) for u,v in ((t-w,z-.7),(t+w,z-.7),(t+w,z+.7),(t-w,z+.7))),
                                   lights.choice(("jfar","jgold")))
                for k in range(windows):
                    z = base+(k+.55)*(h-base)/windows
                    height = min(1.2,(h-base)/windows*.24)
                    bays = max(1, int(length/4.8)) if math.hypot(*a)<940 else 1
                    for j in range(bays):
                        lo,hi = (j+.11)/bays,(j+.89)/bays
                        key = "window" if col != "jsblue" else "glasswall"
                        if not far and lights.random() < (.14 if apt else .64 if hot[k] else .12):
                            lit = "jnwin"+lights.choice("wwyycw")+lights.choice("112")+"X"+key
                            colors[lit] = colors[key]
                            key = lit
                        city.quad(point(lo,z-height),point(hi,z-height),point(hi,z+height),point(lo,z+height),key)
                if windows and h>27 and length>16 and math.hypot(*a)<920:
                    for i in range(1,round(length/16)):
                        u = i/round(length/16)
                        city.beam(point(u,0),point(u,h+1),1.05,col)

    def arena(x,y,rx,ry,h,main):
        # 주경기장 장축은 종합운동장 길과 나란하다
        yaw = -.46
        def pt(t,r,z):
            u,v = rx*r*math.cos(t),ry*r*math.sin(t)
            return (x+u*math.cos(yaw)-v*math.sin(yaw),y+u*math.sin(yaw)+v*math.cos(yaw),z)
        n = 80 if main else 44
        for i in range(n):
            a,b = math.tau*i/n,math.tau*(i+1)/n
            def profile(t):
                wave = 10*math.sin(t)**2
                return ([(.88,0),(1,27+wave),(1.01,32+wave),(.86,34+wave),(.67,35+wave),
                         (.67,33+wave),(.94,29+wave),(.87,25),(.61,2),(.61,0)] if main else
                        [(.91,0),(.91,h*.45),(1,h*.57),(1,h*.61),(.89,h*.77),(.68,h*.91),(.38,h*.98),(.03,h)])
            l,r = [[pt(t,*q) for q in profile(t)] for t in (a,b)]
            mats = (["concrete","white","steel","white","seam","roof","glass","step","concrete"] if main else
                    ["glasswall","concrete","white","steel","steel","jsroof","jsroof"])
            for j,c in enumerate(mats):
                city.quad(l[j],r[j],r[j+1],l[j+1],c)
            city.beam(pt(a,.925 if main else .92,0),l[1 if main else 2],1.6,"white")
            city.beam(l[2],l[4 if main else -1],.52,"seam")
        if main:
            for u,v in ((-110,-106),(105,96),(93,-115)):
                city.box((x+u,y+v,31),(2,2,62),0,"yellow")
                city.box((x+u*.76,y+v,61),(85,1.6,2),.15,"yellow")
                city.box((x+u,y+v,63),(4,4,3),0,"white")
            for i in range(12):
                city.box((x+155,y-80+i*9,1.6),(6,7,3),0,"steel" if i%3 else "sign")
        else:
            city.box((x,y,h-.4),(rx*.1,ry*.1,1),0,"white")

    for b in data["buildings"]:
        name,p,h = b["n"],b["p"],b["h"]
        blocks.add(p,0,p)
        xs,ys = zip(*p)
        x,y = (max(xs)+min(xs))/2,(max(ys)+min(ys))/2
        d = math.hypot(x-43.6,y)
        if b["k"]=="roof" and d<160:
            continue  # 육교를 아래에서 상판, 기둥, 지붕으로 나누어 만든다
        if name in ("올림픽 주경기장","잠실체육관","서울특별시 학생체육관"):
            arena(x,y,(max(xs)-min(xs))/2,(max(ys)-min(ys))/2,h,name=="올림픽 주경기장")
        elif name == "잠실실내수영장":
            block(p,0,h-5,"white",4)
            for j in range(15):
                u = (j-7)*5
                city.box((x+.917*u,y-.399*u,h-5+4*(1-(u/38)**2)),(5.1,127,1.8),-.41,"steel" if j%3 else "white")
                city.box((x+.917*u,y-.399*u,h-7.6),(5,126,6+7*(1-(u/38)**2)),-.41,"concrete")
        elif name == "트레이드타워":
            for j in range(6):
                q = [p[0],*p[1:6],p[10-j],p[11+j]] if j<5 else [p[1],*p[2:5]]
                block(q,h*j/6,h*(j+1)/6,"jsblue",9,"steel")
        elif name in ("파르나스타워","아셈타워"):
            block(p,0,h,"jsblue" if h>180 else "glasswall",int(h/4),"steel")
            for a,c in zip(p,p[1:]+p[:1]):
                n = max(1,int(math.dist(a,c)/5))
                for k in range(n):
                    q = tuple(u+(v-u)*k/n for u,v in zip(a,c))
                    city.beam((*q,0),(*q,h+1),.7,"steel")
        else:
            apt = b["k"]=="apartments"
            col = "glasswall" if h>90 else ("tower","white","curb","concrete")[int(x+y)%4]
            floors = int(h/3.3) if d<700 or h>70 else min(5,int(h/5)) if apt or h>28 else 0
            block(p,0,h,col,floors,apt=apt)
            if h>25 and d<1000 and inside(x,y,p):
                a,c = max(zip(p,p[1:]+p[:1]),key=lambda pair:math.dist(*pair))
                yaw = math.atan2(c[1]-a[1],c[0]-a[0])
                city.box((x,y,h+1.2),(min(19,math.dist(a,c)*.52),5,2.4),yaw,"steel")
                city.box((x,y,h+2.8),(4,3,1),yaw,"concrete")

    routes = [r for r in data["roads"]+data["foot"] if not r["tunnel"] and r["layer"]>=0]
    levels = {}
    for r in routes:
        if r["bridge"]:
            for p in (r["p"][0], r["p"][-1]):
                levels[tuple(p)] = max(levels.get(tuple(p),0),max(1,r["layer"])*5)
    for route_id,r in enumerate(routes):
        p,kind = r["p"],r["k"]
        foot = kind in ("pedestrian","footway","path","steps","cycleway")
        lanes = r["lanes"] or dict(primary=4,secondary=3,trunk=3,tertiary=2,residential=2).get(kind,1)
        if r["n"]=="올림픽로" and not r["lanes"] and kind=="primary" and min(v for u,v in p)<0 and max(v for u,v in p)>-160 and p[-1][1]>p[0][1]:
            lanes = 8
        width = (5 if kind=="pedestrian" else 2.3) if foot else lanes*3.25+.7
        base = (.08 if foot else .12+min(8,lanes)*.008)+.0001*(route_id%59)
        lengths = [math.dist(a,b) for a,b in zip(p,p[1:])]
        total = sum(lengths)
        z0,z1 = levels.get(tuple(p[0]),0),levels.get(tuple(p[-1]),0)
        def elevation(t):
            if r["bridge"]:
                return base+max(1,r["layer"])*5
            return base+max(0,z0-t*.075,z1-(total-t)*.075)
        run = 0
        for a,b,l in zip(p,p[1:],lengths):
            za,zb = elevation(run),elevation(run+l)
            run += l
            if l < .05:
                continue
            roads.add([a,b],width/2+4,(a,b,width/2))
            strip(a,b,width,za,"curb" if foot else "jsstreet",end=zb)
            if r["bridge"]:
                ang = math.atan2(b[1]-a[1],b[0]-a[0])
                city.box(((a[0]+b[0])/2,(a[1]+b[1])/2,za-.65),(l,width+.5,1.25),ang,"concrete")
                # 탄천 고가도로는 짧은 현이 이어져도 약 30m마다 교각을 두고
                # 기둥과 받침보를 상판 아래로 맞물린다.
                if min(math.hypot(x,y-310) for x,y in (a,b))<850 and max(a[1],b[1])>75:
                    for sign in (-1,1):
                        u,v = -math.sin(ang)*width*.49*sign, math.cos(ang)*width*.49*sign
                        city.beam((a[0]+u,a[1]+v,za+.22),(b[0]+u,b[1]+v,zb+.22),.48,"concrete")
                    for j in range(math.ceil((run-l-15)/30), math.ceil((run-15)/30)):
                        t = (15+30*j-run+l)/l
                        x,y = a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t
                        top = za-1.18
                        city.box((x,y,top-.48),(2.6,width*.95,.96),ang,"concrete")
                        city.box((x,y,(top-.8)/2),(2.2,min(4,width*.58),top-.8),ang,"concrete")
                        assert top > .8 and top > za-.65-1.25/2
                else:
                    for j in range(int(l/32)):
                        t = (j+.5)/int(l/32)
                        city.box((a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,za/2),(2,width*.55,za-.2),ang,"concrete")
            if lanes>=2:
                for j in range(lanes+1):
                    off = width*(j/lanes-.5)*.96
                    strip(a,b,.16,za+.012,"stripe" if lanes>=6 and j==lanes/2 else "lane",off,zb+.012)
            if lanes>=3 and math.hypot(*a)<720:
                ang = math.atan2(b[1]-a[1],b[0]-a[0])
                for j in range(math.ceil((run-l-18)/40),math.ceil((run-18)/40)):
                    t = (18+40*j-run+l)/l
                    street(a[0]+(b[0]-a[0])*t-math.sin(ang)*width/2,
                           a[1]+(b[1]-a[1])*t+math.cos(ang)*width/2,za+(zb-za)*t)
            if r["n"]=="올림픽로" and kind=="primary" and b[1]>a[1] and l>48 and math.hypot(*a)<300:
                ang = math.atan2(b[1]-a[1],b[0]-a[0])
                for j in range(int(l/26)):
                    t,off = (j+.5)/int(l/26),width/2-2
                    x,y = a[0]+(b[0]-a[0])*t-math.sin(ang)*off,a[1]+(b[1]-a[1])*t+math.cos(ang)*off
                    for z,h,c in ((.87,1.4,("sign","green_top","red_ad")[j%3]),(2.18,1.22,"glass"),(2.9,.24,"white")):
                        city.box((x,y,z+za+(zb-za)*t-.16),(11,2.5,h),ang,c)

                    for end,col in ((1,"jhead"),(-1,"jtail")):
                        for side in (-.91,.91):
                            night.box((x+5.54*end*math.cos(ang)-side*math.sin(ang),
                                       y+5.54*end*math.sin(ang)+side*math.cos(ang),za+(zb-za)*t+.72),
                                      (.13,.38,.23),ang,col)

    def free(x,y,margin):
        return (math.hypot(x-43.6,y)>margin+103 and
                not any(dist(x,y,a,b)<w+margin for a,b,w in roads.near(x,y)) and
                not any(inside(x,y,p) for p in blocks.near(x,y)) and
                not any(inside(x,y,p) for p in water.near(x,y)))

    def plant(x,y,size,gap):
        x,y = round(x),round(y)
        if any((x-u)**2+(y-v)**2 < gap**2 for u,v in planted.near(x,y)):
            return
        planted.add([(x,y)],12,(x,y))
        trees.append((x,y,size))

    for x,y,_ in data["trees"]:
        if math.hypot(x-43.6,y)>104:
            plant(x,y,rng.uniform(.85,1.32),1)
    for p,kind in gardens:
        xs,ys = zip(*p)
        near = min(math.hypot(x-43.6,y) for x,y in p)<400
        step = 5 if near else 18
        for u in range(int(min(xs)),int(max(xs)),step):
            for v in range(int(min(ys)),int(max(ys)),step):
                x,y = u+rng.random()*step,v+rng.random()*step
                if math.hypot(x,y)<1450 and inside(x,y,p) and free(x,y,1):
                    plant(x,y,rng.uniform(.85,1.55),step*.8)

    # 정사사진에서 읽은 경사로와 육교. 3루 쪽 육교는 지도에서 roof로 분류됨.
    ramps = [
        [(220,215),(193,227),(151,235),(146,246),(146,279),(160,285),(172,247)],
        [(317,170),(339,145),(378,103),(410,108),(390,140),(391,159)],
        [(686,270),(710,246),(697,188),(649,170),(641,180),(655,208),(656,230)],
        [(741,543),(760,564),(770,603),(726,637),(714,620),(745,596)]]
    for route in ramps:
        p = [sky(*q) for q in route]
        x,y = p[0]
        angle = math.atan2(y,x-43.6)
        start = (43.6+100.7*math.cos(angle),100.7*math.sin(angle))
        strip(start,p[0],6.4,6.3,"curb")
        for off in (-3.05,3.05):
            def rail(pt):
                return (pt[0]-off*math.sin(angle),pt[1]+off*math.cos(angle),6.7)
            city.beam(rail(start),rail(p[0]),.75,"white")
        lengths = [math.dist(a,b) for a,b in zip(p,p[1:])]
        landing = sum(lengths[:2]) if route is ramps[-1] else 0
        def height(s):
            return 6.3-6.18*max(0,s-landing)/(sum(lengths)-landing)
        run = 0
        for j,(a,b,l) in enumerate(zip(p,p[1:],lengths)):
            ang = math.atan2(b[1]-a[1], b[0]-a[0])
            za = height(run)
            run += l
            zb = height(run)
            strip(a,b,6.4,za,"curb",end=zb)
            for off in (-3.05,3.05):
                def side(pt,h):
                    return (pt[0]-math.sin(ang)*off,pt[1]+math.cos(ang)*off,h)
                for h in (-.28,.32,.94):
                    city.beam(side(a,za+h),side(b,zb+h),.61,"white")
                strip(a,b,.25,za+.055,"sky" if off<0 else "red_ad",off*.76,zb+.055)
            city.box((*a,za-.34),(6.35,6.35,.62),ang,"curb")
            if za>.9:
                city.box((*a,za/2-.25),(1.15,4,za-.5),ang,"concrete")
            if j==0:
                city.box((*b,zb+3.25),(7,8,.22),ang,"green_top")
                for off in (-3.05,3.05):
                    city.box(side(b,zb+1.65),(.18,.18,3.3),ang,"steel")
            roads.add([a,b],6,(a,b,3.5))

    a,b = sky(770,603),sky(920,579)
    ang = math.atan2(b[1]-a[1],b[0]-a[0])
    strip(a,b,9,6.32,"step")
    for off in (-4.25,4.25):
        def rail(q,z):
            return (q[0]-off*math.sin(ang),q[1]+off*math.cos(ang),z)
        for z in (6.55,6.96,7.37):
            city.beam(rail(a,z),rail(b,z),.4,"white")
    for i in range(17):
        u = 770+150*i/16
        x,y = sky(u,603-24*i/16)
        ang = math.atan2(b[1]-a[1],b[0]-a[0])
        city.box((x,y,6.08),(3.1,9.15,.45),ang,"concrete")
        if i in (2,14):
            city.box((x,y,3),(1.15,7,6),ang,"white")
        if i>2:
            city.box((x,y,9.03),(.22,9,.24),ang,"steel")
            for sign in (-1,1):
                city.box((x-sign*4.35*math.sin(ang),y+sign*4.35*math.cos(ang),7.55),(.17,.17,3),ang,"white")
    strip(sky(801,598),b,8.85,8.91,"jsroof")
    for i in range(36):
        x,y = sky(920+i*.32,579+1.46*i)
        h = 6.32-.17*i
        city.box((x,y,h/2),(.51,7,h),-.49,"concrete")

    # 1루 쪽 길과 나무 띠. 외야 뒤 버스 승강장까지 이어지는 숲
    def path(points,w,col,z):
        for u,v in zip(points,points[1:]):
            a,b = sky(*u),sky(*v)
            strip(a,b,w,z,col)
            roads.add([a,b],w/2+4,(a,b,w/2))

    path([(117,0),(106,245),(122,528),(146,739),(166,850)],4,"jsstreet",.142)
    path([(5,0),(46,479),(70,680),(95,925)],13,"jsstreet",.149)
    path([(708,-70),(760,103),(804,290),(858,593),(886,743)],24,"road",.166)
    for j in range(3):
        x,y = sky(654+j*12,111+j*3)
        for z,h,c in ((.84,1.35,("jsblue","red_ad","white")[j]),(2.1,1.2,"glass"),(2.8,.22,"white")):
            city.box((x,y,z),(11,2.55,h),-.03,c)
    for i in range(-3,4):
        strip(sky(760,103),sky(886,743),.15,.177,"stripe" if not i else "lane",i*3.3)
    for u,v in ((796,285),(849,544),(890,756)):
        for i in range(-12,13):
            strip(sky(u+3*i-1,v-8),sky(u+3*i+1,v+8),.52,.19,"white")
    patch = [sky(*q) for q in [(136,47),(454,29),(474,170),(341,159),(187,230),
             (139,396),(153,570),(228,690),(361,778),(487,802),(617,755),(581,829),
             (255,946),(111,889),(62,353)]]
    fill(patch,.044,"lawn")
    for _ in range(8000):
        x,y = sky(rng.uniform(60,620),rng.uniform(25,926))
        if inside(x,y,patch) and math.hypot(x-43.6,y)>109 and free(x,y,1.0):
            plant(x,y,rng.uniform(.85,1.45),4.7)

    # 홈 뒤와 정문 건너편 주차열. 항공사진에서 잰 각 열의 양 끝
    def parking(a,b,count,occupied):
        a,b = sky(*a),sky(*b)
        ang = math.atan2(b[1]-a[1],b[0]-a[0])
        for j in range(count):
            u = j/count
            x,y = a[0]+u*(b[0]-a[0]),a[1]+u*(b[1]-a[1])
            if math.hypot(x-43.6,y)<106 or any(math.hypot(x-u,y-v)<3 for u,v in planted.near(x,y)):
                continue
            def edge(w):
                return x-w*math.sin(ang),y+w*math.cos(ang)
            strip(edge(-2.5),edge(2.5),.12,.11,"lane")
            if rng.random()<occupied:
                x,y = x+1.27*math.cos(ang),y+1.27*math.sin(ang)
                city.box((x,y,.61),(1.85,4.6,.87),ang,rng.choice(("paint","steel","dark","white","sign")))
                city.box((x,y,1.28),(1.67,2.6,.54),ang,"glass")
    for u in (462,505,541,601,632):
        parking((u,45),(u-24,158),14,.8 if u<520 else .18)
    for u in (829,892,927,978,1012):
        parking((u,16),(u+22,191),21,.63)
    for v in (298,343,391,442,489,535):
        parking((965,v),(1145,v-33),22,.14)
    parking((857,311),(895,532),27,.89)
    # 3루 광장 바닥 줄눈과 가로수
    for i in range(17):
        for j in range(11):
            x,y = 582+14*i,650+14*j
            a = sky(x,y)
            if not (108<math.hypot(a[0]-43.6,a[1])<142 and free(*a,1)):
                continue
            for dx,dy in ((14,0),(0,14)):
                strip(a,sky(x+dx,y+dy),.16,.058,"curb")
    for u,v in [(740+i*3,282+i*18) for i in range(15)]+[(633+i*14,768-i*13) for i in range(9)]:
        x,y = sky(u,v)
        if free(x,y,1):
            plant(x,y,.82,4)
    for u,v in [(984+i*11,207-i*2) for i in range(21)]+[(1150,221+i*11) for i in range(28)]:
        x,y = sky(u,v)
        if free(x,y,1):
            plant(x,y,rng.uniform(.8,1.2),3.5)
    for u,v in ((468,844),(515,837)):
        x,y = sky(u,v)
        for i in (-4,0,4):
            city.box((x+.46*i,y+.89*i,1.65),(.15,.15,3.3),0,"steel")
        city.box((x,y,3.34),(3.6,11,.24),-.48,"roof")
    # 탄천 수면 양옆의 둔치. 지도에 없는 지표만 추가하고 기존 물과 도로 아래에 둔다.
    colors.update(jsmeadow="849B56", jssedge="617F46", jslot="737878", jspath="B8A68A", jscreek="40717E")
    def shore(x, v):
        return x, v-.425*x

    fill([shore(x,v) for x,v in [(-525,231),(-140,202),(65,200),(198,185),(260,171),
                                  (410,252),(513,293),(510,452),(-510,454)]], .012, "jsmeadow")
    for v,width,col in ((302,29,"jssedge"),(406,25,"jssedge"),(279,4,"jspath"),(422,5,"jspath"),
                        (200,6,"jsstreet"),(214,6,"jssedge")):
        lo,hi = (-490,445) if v>250 else (-181,178)
        strip(shore(lo,v),shore(hi,v),width,.028 if col=="jssedge" else .042,col)
    # 정문 반대편 하천변 주차열. 수목 배치와 난수열을 공유하지 않는다.
    parking_rng = random.Random(1204)
    angle = -math.atan(.425)
    for x0,x1 in ((-180,-68),(-51,70),(85,175)):
        fill([shore(x,v) for x,v in ((x0,223),(x1,223),(x1,269),(x0,269))], .046, "jslot")
        for v in (226,238,244,256,262):
            for x in range(x0+4,x1-3,3):
                u,w = shore(x,v)
                if not free(u,w,3.4):
                    continue
                strip((u-1,w-2.35),(u+1,w+2.35),.105,.053,"lane")
                if parking_rng.random()<.29:
                    c = parking_rng.choice(("white","steel","glass","tower","paint","sign"))
                    city.box((u+1.42,w-.6,.55),(1.87,4.5,.87),angle,c)
                    city.box((u+1.42,w-.6,1.19),(1.65,2.5,.53),angle,"glass")
        for x in (x0+2,x1-2):
            strip(shore(x,197),shore(x,267),5.4,.055,"jslot")
            roads.add([shore(x,197),shore(x,267)],6, (shore(x,197),shore(x,267),2.7))
    for x in range(-260,210,8):
        for v in (217,273):
            u,w = shore(x,v+parking_rng.uniform(-2,2))
            if free(u,w,2):
                plant(u,w,parking_rng.uniform(.68,1.18),5)

    print("JamsilTrees",len(trees),"City triangles",sum(len(f)-2 for f in city.f))
    return trees

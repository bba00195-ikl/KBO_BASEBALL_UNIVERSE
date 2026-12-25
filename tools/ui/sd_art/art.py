"""쇼다운 관문 칸 그림 (원본 디자인, 상표 없음). SVG 를 크롬 헤드리스로 그려 data/ui/club 에 PNG 로 쓴다.
python art.py  →  sd_gate.png sd_gate_now.png sd_boss.png sd_boss_now.png sd_gate_lock.png sd_boss_lock.png"""
import os, subprocess, sys, tempfile
from PIL import Image, ImageEnhance, ImageFilter, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'data', 'ui', 'club'))
CHROME = r'C:\Program Files\Google\Chrome\Application\chrome.exe'
N = 512
INK = '#121318'

def bg(now):
    glow = '''<radialGradient id="fire" cx="50%" cy="58%" r="55%">
      <stop offset="0" stop-color="#FFE08A"/><stop offset=".28" stop-color="#FF8A1E"/>
      <stop offset=".6" stop-color="#E4251D" stop-opacity=".9"/><stop offset="1" stop-color="#E4251D" stop-opacity="0"/></radialGradient>''' if now else ''
    rays = ''.join(f'<polygon points="256,300 {256+700*__import__("math").cos(a):.0f},{300+700*__import__("math").sin(a):.0f} {256+700*__import__("math").cos(a+0.16):.0f},{300+700*__import__("math").sin(a+0.16):.0f}" fill="#fff" opacity=".07"/>'
                   for a in [i*0.39 for i in range(16)])
    stripes = ''.join(f'<rect x="{-400+i*90}" y="-200" width="34" height="1100" fill="#000" opacity=".10" transform="rotate(35 256 256)"/>' for i in range(14))
    return f'''<defs>
    <linearGradient id="red" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#F0383A"/><stop offset=".55" stop-color="#D21E24"/><stop offset="1" stop-color="#8E0E14"/></linearGradient>
    <radialGradient id="vig" cx="50%" cy="45%" r="75%"><stop offset=".55" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".55"/></radialGradient>
    <linearGradient id="capg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFFFFF"/><stop offset="1" stop-color="#D9DCE2"/></linearGradient>
    <linearGradient id="jer" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFFFFF"/><stop offset="1" stop-color="#C9CDD5"/></linearGradient>
    <linearGradient id="bat" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#FFFFFF"/><stop offset=".6" stop-color="#ECEEF2"/><stop offset="1" stop-color="#B9BEC8"/></linearGradient>
    {glow}</defs>
    <rect width="{N}" height="{N}" fill="url(#red)"/>{stripes}{rays}
    {'<rect width="512" height="512" fill="url(#fire)"/>' if now else ''}
    <rect width="{N}" height="{N}" fill="url(#vig)"/>'''

def bat(angle):
    # 손잡이(아래)에서 배럴(위)로 굵어지는 방망이, 길이 470
    return f'''<g transform="rotate({angle} 256 300)">
      <path d="M248,520 L264,520 L270,330 C276,250 282,170 284,104 C285,82 276,74 256,74 C236,74 227,82 228,104 C230,170 236,250 242,330 Z"
        fill="url(#bat)" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <ellipse cx="256" cy="522" rx="20" ry="9" fill="#E7E9EE" stroke="{INK}" stroke-width="7"/>
      <path d="M249,470 L263,470 M249,452 L263,452 M248,434 L264,434" stroke="#8A909C" stroke-width="5"/>
    </g>'''

def head(now, scale=1.0, dy=0):
    eye = '#FFFFFF' if not now else '#FFE7A8'
    mask = INK if not now else '#2A0A0A'
    return f'''<g transform="translate(256 {300+dy}) scale({scale}) translate(-256 -300)">
      <!-- 목 -->
      <path d="M214,360 L298,360 L306,418 L206,418 Z" fill="{mask}"/>
      <!-- 얼굴(복면) -->
      <path d="M176,262 C176,350 210,392 256,392 C302,392 336,350 336,262 Z" fill="{mask}" stroke="{INK}" stroke-width="7"/>
      <!-- 눈 -->
      <path d="M196,300 C212,288 236,290 248,304 C234,318 210,318 196,300 Z" fill="{eye}"/>
      <path d="M316,300 C300,288 276,290 264,304 C278,318 302,318 316,300 Z" fill="{eye}"/>
      <path d="M190,284 L246,298" stroke="{mask}" stroke-width="12" stroke-linecap="round"/>
      <path d="M322,284 L266,298" stroke="{mask}" stroke-width="12" stroke-linecap="round"/>
      <!-- 모자 몸통 -->
      <path d="M168,262 C166,190 204,150 256,150 C308,150 346,190 344,262 Z" fill="url(#capg)" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M256,152 L256,258 M214,164 C204,196 200,228 202,258 M298,164 C308,196 312,228 310,258" stroke="#A9AFBA" stroke-width="4" fill="none"/>
      <circle cx="256" cy="152" r="9" fill="#fff" stroke="{INK}" stroke-width="6"/>
      <!-- 앞판 -->
      <path d="M206,248 C230,236 282,236 306,248" stroke="#C2C7D0" stroke-width="5" fill="none"/>
      <!-- 챙 -->
      <path d="M150,268 C190,250 322,250 362,268 C352,288 320,294 256,292 C192,294 160,288 150,268 Z" fill="#F4F5F8" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M170,276 C210,286 302,286 342,276" stroke="#BFC4CD" stroke-width="4" fill="none"/>
    </g>'''

def body_gate(now):
    return f'''<path d="M66,520 C76,452 128,420 200,404 L256,440 L312,404 C384,420 436,452 446,520 Z" fill="url(#jer)" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M200,404 L256,470 L312,404" fill="none" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M206,410 L256,458 L306,410" fill="none" stroke="#D21E24" stroke-width="7"/>'''

def body_boss(now):
    # 팔짱 낀 상체, 단추 줄
    return f'''<path d="M40,520 C48,430 110,392 196,380 L256,420 L316,380 C402,392 464,430 472,520 Z" fill="url(#jer)" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M196,380 L256,446 L316,380" fill="none" stroke="{INK}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M202,386 L256,436 L310,386" fill="none" stroke="#D21E24" stroke-width="7"/>
      <path d="M256,446 L256,520" stroke="#A9AFBA" stroke-width="5"/>
      <circle cx="268" cy="470" r="5" fill="#8A909C"/><circle cx="268" cy="500" r="5" fill="#8A909C"/>
      <path d="M120,510 L334,446" stroke="{INK}" stroke-width="64" stroke-linecap="round"/>
      <path d="M120,510 L334,446" stroke="#E9EBEF" stroke-width="50" stroke-linecap="round"/>
      <circle cx="340" cy="444" r="26" fill="{INK}"/>
      <path d="M392,510 L178,446" stroke="{INK}" stroke-width="64" stroke-linecap="round"/>
      <path d="M392,510 L178,446" stroke="#F6F7F9" stroke-width="50" stroke-linecap="round"/>
      <circle cx="172" cy="444" r="26" fill="{INK}"/>
      <path d="M150,494 L250,464" stroke="#BCC1CA" stroke-width="5"/>'''

def svg(kind, now):
    if kind == 'gate':
        inner = bat(-42) + bat(42) + body_gate(now) + head(now, 1.0, 0)
    else:
        chev = ''.join(f'<path d="M-40,{120+i*120} L256,{-60+i*120} L552,{120+i*120}" stroke="#000" stroke-opacity=".13" stroke-width="44" fill="none"/>' for i in range(6))
        inner = chev + body_boss(now) + head(now, 0.92, -36)
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{N}" height="{N}" viewBox="0 0 {N} {N}">{bg(now)}{inner}</svg>'

def render(s, png):
    d = tempfile.mkdtemp()
    h = os.path.join(d, 'a.html')
    open(h, 'w', encoding='utf-8').write(f'<html><body style="margin:0;background:transparent">{s}</body></html>')
    subprocess.run([CHROME, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
                    f'--screenshot={png}', f'--window-size={N},{N}', 'file:///' + h.replace('\\', '/')], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def lock(src, dst):
    im = Image.open(src).convert('RGB')
    g = ImageEnhance.Color(im).enhance(0.0)
    g = ImageEnhance.Brightness(g).enhance(0.42)
    g = ImageEnhance.Contrast(g).enhance(0.8)
    d = ImageDraw.Draw(g, 'RGBA')
    cx, cy = N // 2, N // 2 + 10
    k, w = (18, 19, 24, 255), (238, 240, 244, 255)
    d.arc([cx - 58, cy - 118, cx + 58, cy - 2], 180, 360, fill=k, width=34)
    d.line([cx - 41, cy - 60, cx - 41, cy - 10], fill=k, width=34); d.line([cx + 41, cy - 60, cx + 41, cy - 10], fill=k, width=34)
    d.arc([cx - 51, cy - 111, cx + 51, cy - 9], 180, 360, fill=w, width=20)
    d.line([cx - 41, cy - 60, cx - 41, cy - 10], fill=w, width=20); d.line([cx + 41, cy - 60, cx + 41, cy - 10], fill=w, width=20)
    d.rounded_rectangle([cx - 82, cy - 22, cx + 82, cy + 104], 20, fill=w, outline=k, width=9)
    d.ellipse([cx - 15, cy + 20, cx + 15, cy + 50], fill=k)
    d.polygon([(cx - 8, cy + 40), (cx + 8, cy + 40), (cx + 12, cy + 80), (cx - 12, cy + 80)], fill=k)
    g.save(dst)

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for kind in ('gate', 'boss'):
        for now in (False, True):
            p = os.path.join(OUT, f'sd_{kind}{"_now" if now else ""}.png')
            render(svg(kind, now), p)
            Image.open(p).convert('RGB').save(p)
        lock(os.path.join(OUT, f'sd_{kind}.png'), os.path.join(OUT, f'sd_{kind}_lock.png'))
    gem = '''<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512"><defs>
      <linearGradient id="g1" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#FFE48A"/><stop offset="1" stop-color="#E39A00"/></linearGradient>
      <linearGradient id="g2" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFF6CF"/><stop offset="1" stop-color="#F5B81F"/></linearGradient></defs>
      <polygon points="96,190 176,96 336,96 416,190 256,440" fill="url(#g1)" stroke="#5A3A00" stroke-width="14" stroke-linejoin="round"/>
      <polygon points="96,190 416,190 256,440" fill="#E9A400"/>
      <polygon points="176,96 336,96 300,190 212,190" fill="url(#g2)"/>
      <polygon points="96,190 176,96 212,190" fill="#FFD45C"/><polygon points="416,190 336,96 300,190" fill="#F2B11A"/>
      <polygon points="212,190 300,190 256,440" fill="#FFD04A"/>
      <path d="M96,190 L416,190 M176,96 L212,190 L256,440 L300,190 L336,96" stroke="#5A3A00" stroke-width="8" fill="none" stroke-linejoin="round"/>
      <polygon points="96,190 176,96 336,96 416,190 256,440" fill="none" stroke="#5A3A00" stroke-width="14" stroke-linejoin="round"/></svg>'''
    p = os.path.join(OUT, 'sd_gem.png'); render(gem, p)
    def coin(x, y, r=78, t=16):
        return (f'<ellipse cx="{x}" cy="{y+t}" rx="{r}" ry="{r*0.42:.0f}" fill="#9A6400" stroke="#4A3000" stroke-width="8"/>'
                f'<rect x="{x-r}" y="{y}" width="{2*r}" height="{t}" fill="#C98A00"/>'
                f'<path d="M{x-r},{y} L{x-r},{y+t} M{x+r},{y} L{x+r},{y+t}" stroke="#4A3000" stroke-width="8"/>'
                f'<ellipse cx="{x}" cy="{y}" rx="{r}" ry="{r*0.42:.0f}" fill="url(#cg)" stroke="#4A3000" stroke-width="8"/>'
                f'<ellipse cx="{x}" cy="{y}" rx="{r*0.68:.0f}" ry="{r*0.28:.0f}" fill="none" stroke="#B87C00" stroke-width="6"/>')
    stack = ''.join(coin(300, 400 - i * 30) for i in range(7)) + ''.join(coin(180, 430 - i * 30, 74) for i in range(3))
    stack += coin(176, 330, 74).replace('cx="176" cy="330" rx="74" ry="31" fill="url(#cg)"', 'cx="176" cy="330" rx="74" ry="31" fill="url(#cg)"')
    coins = f'''<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512"><defs>
      <linearGradient id="cg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#FFF1A8"/><stop offset=".45" stop-color="#FFC928"/><stop offset="1" stop-color="#E39A00"/></linearGradient></defs>
      {stack}
      <path d="M420,110 L428,134 L452,142 L428,150 L420,174 L412,150 L388,142 L412,134 Z" fill="#FFE27A"/>
      <path d="M96,170 L101,186 L117,191 L101,196 L96,212 L91,196 L75,191 L91,186 Z" fill="#FFE27A"/></svg>'''
    p = os.path.join(OUT, 'sd_coins.png'); render(coins, p)
    print('done', OUT)

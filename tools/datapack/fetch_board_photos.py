"""전광판 가운데 칸에 쓸 선수 얼굴 사진과 등번호를 모은다.

- 등번호: data/raw/kbo_2026/html/<KBO번호>_*.html (KBO 선수 기록 페이지 사본)의 lblBackNo
  -> data/ui/board/numbers.json  {"kbo:p50996": 53, ...}
- 얼굴 사진: 네이버 스포츠 선수 사진(배경 투명 PNG, 210x262)
  -> data/ui/board/photos/p<KBO번호>.png  (초상이라 git 에 넣지 않는다, .gitignore)

python -I tools/datapack/fetch_board_photos.py [--photos]
"""
import glob, json, os, re, sys, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HTML = os.path.join(ROOT, 'data', 'raw', 'kbo_2026', 'html')
OUT = os.path.join(ROOT, 'data', 'ui', 'board')
PHOTO = 'https://sports-phinf.pstatic.net/player/kbo/default/{}.png'


def numbers():
    found = {}
    for f in sorted(glob.glob(os.path.join(HTML, '*.html'))):
        kbo = os.path.basename(f).split('_')[0]
        m = re.search(r'lblBackNo">(\d+)<', open(f, encoding='utf8', errors='ignore').read())
        if m:
            found['kbo:p' + kbo] = int(m.group(1))
    with open(os.path.join(OUT, 'numbers.json'), 'w', encoding='utf8') as w:
        json.dump(dict(sorted(found.items())), w, ensure_ascii=False, indent=0)
    return found


def fetch(kbo):
    path = os.path.join(OUT, 'photos', 'p%s.png' % kbo)
    if os.path.exists(path):
        return True
    try:
        req = urllib.request.Request(PHOTO.format(kbo), headers={'User-Agent': 'Mozilla/5.0'})
        data = urllib.request.urlopen(req, timeout=10).read()
        open(path, 'wb').write(data)
        return True
    except Exception:
        return False


def photos(ids):
    """네 개씩 나눠 받는다. 없는 사진(404)은 건너뛴다"""
    from concurrent.futures import ThreadPoolExecutor
    os.makedirs(os.path.join(OUT, 'photos'), exist_ok=True)
    with ThreadPoolExecutor(4) as pool:
        done = list(pool.map(fetch, ids))
    return sum(done), len(done) - sum(done)


if __name__ == '__main__':
    n = numbers()
    print('numbers', len(n))
    if '--photos' in sys.argv:
        ids = sorted({os.path.basename(f).split('_')[0] for f in glob.glob(os.path.join(HTML, '*.html'))})
        print('photos', *photos(ids))

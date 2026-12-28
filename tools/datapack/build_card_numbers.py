"""카드 선수의 등번호 기록을 만든다 -> data/packs/kbo_2026/cards/uniform_numbers.json

- 현역: KBO 선수 페이지의 번호를 글자 그대로 적는다 ("02" 와 "2", "0" 과 "00" 은 다른 번호다).
- 2027년 새 번호가 알려진 선수는 NEW_2027 로 바꾼다. 새 구단 번호가 아직 없으면 status "undecided" 로 두고
  지난 구단 번호를 oldNumber 에 남긴다.
- 과거 선수: 카드 시즌에 실제로 단 번호 (LEGEND, 나무위키 등번호 이력).

python -I -X utf8 tools/datapack/build_card_numbers.py <KBO 번호 모음 json> [--apply]
--apply: 현역 카드 선수의 번호를 게임 자료(players.json, data/ui/board/numbers.json)에도 넣는다. 팩을 다시 만들면 다시 돌린다.
"""
import collections, glob, json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CARDS = os.path.join(ROOT, 'data', 'packs', 'kbo_2026', 'cards')
LIVE = ('live27', 'newuniform27', 'weekly27', 'spotlight27')

# 2027년 번호가 나온 선수 (나무위키 2027년 배번, 2026-12-27 확인)
NEW_2027 = {'62404': '5', '66108': '17', '62700': '16', '77532': '31', '50657': '22', '990201': '58', '51359': '16', '55767': '12'}
# 구단을 옮겨 새 번호가 아직 나오지 않은 선수
MOVED = {'79365', '64166', '66112', '52208', '63248', '65653', '61353', '64340', '68242', '62864', '67246', '50812', '56464', '31009', '50204'}
# 군 복무에서 돌아왔거나 번호를 넘겨 다시 받는 선수 (공식 페이지에는 예전 번호가 남아 있다)
RETURNED = {'52873', '54561', '53992', '54608', '69516', '50092', '54460'}
# 사용자가 정한 번호 (2026-12-27). 김민식·박동원·김호령·고종욱은 앞 선수가 비켜 준 예전 번호를 그대로 단다
ASSIGNED = {'50108': '27', '53296': '22', '64166': '24', '52873': '24', '68362': '29', '50357': '5', '54460': '40',
            '69516': '21', '54561': '61', '64340': '16', '53992': '3', '50092': '8', '31009': '25', '66112': '27',
            '52208': '24', '62864': '24', '79365': '27', '65653': '27', '61353': '57',
            '67246': '50', '68242': '63', '63248': '33', '50812': '57', '54608': '30',
            '50204': '9'}  # 박지훈 (박동원 보상선수 두산 -> LG, 2026-12-27)
# 카드 모드에서만 구단·번호를 바꾼 선수. 시즌 모드 자료(players.json, numbers.json)에는 넣지 않는다 (사용자 지시 2026-12-27)
CARD_ONLY = {'50204'}
# 구단별 빈 번호 (영구결번·코치·공식 등록 번호를 뺀 것). 새 외국인과 신인이 앞에서부터 차례로 받는다
FREE = {'lg': [11, 28, 51, 59, 62], 'doosan': [8, 18, 35, 36, 38, 39, 42, 46, 48, 58, 60, 64, 69],
        'ssg': [11, 13, 23, 27, 41, 45, 50, 52, 55, 57, 69], 'kiwoom': [6, 15, 23, 33, 63],
        'hanwha': [14, 15, 24, 26, 30, 36, 56], 'samsung': [5, 6, 15, 29, 43, 49, 57, 59], 'kia': [2, 27, 55, 57, 62],
        'lotte': [9, 18, 24, 30, 37, 48, 65], 'nc': [20, 24, 39, 58, 68, 72, 75], 'kt': [11, 28, 32, 43, 46, 54]}
LEGEND = {
    '80079': '10', '82004': '8', '82234': '21', '83260': '31', '90213': '61', '88110': '44', '98233': '33', '96251': '27',
    '98218': '18', '61240': '40', '89778': '17', '87721': '10', '87760': '35', '88770': '40', '89770': '21', '98742': '32',
    '71752': '52', '82690': '27', '82616': '1', '86612': '47', '82612': '11', '93626': '26', '70646': '27', '78629': '29',
    '75620': '21', '71207': '51', '80536': '3', '82954': '31', '83999': '34', '82374': '8', '86312': '35', '88332': '21',
    '89351': '28', '92301': '20', '98330': '30', '73113': '6', '99810': '35', '65331': '32', '74339': '61', '67025': '24',
    '69032': '32', '94490': '34', '82559': '5', '82121': '33', '96480': '2', '82116': '7', '85110': '41', '94107': '7',
    '94162': '62', '97109': '9', '72133': '33', '80020': '17', '82514': '24', '83540': '11', '92508': '68', '91511': '1',
    '94528': '28', '99534': '34', '99543': '2', '71564': '10', '94629': '27', '64914': '14', '63938': '34', '97571': '61',
    '76118': '46', '78813': '16', '82420': '22', '82667': '26', '83412': '29', '83460': '10', '93410': '10', '94450': '5',
    '71432': '33', '95436': '36', '70425': '25', '97202': '20', '94204': '32', '91818': '18', '93453': '46', '91803': '10',
    '92809': '26', '71845': '45', '75808': '8', '74846': '36', '71837': '0',
}


def as_json(n):
    """0 으로 시작하는 번호("0", "00", "02")는 글자로, 나머지는 숫자로 적는다 (core/include/kbu/domain/uniform.hpp)."""
    return json.dumps(n) if n[0] == '0' else n


def apply(kbo, cards):
    """현역 카드 선수를 기록한 번호로 게임에 넣고, 그 번호를 쓰던 카드 없는 선수는 공식 번호나 빈 번호로 옮긴다."""
    pack = os.path.dirname(CARDS)
    path = os.path.join(pack, 'players.json')
    text = open(path, encoding='utf-8', newline='').read()
    people = {p['id'][5:]: p for p in json.loads(text)['players']}
    teams = json.load(open(os.path.join(pack, 'teams.json'), encoding='utf-8'))['teams']
    org = {i[5:]: t['id'][9:].replace('_futures', '') for t in teams for i in t['roster']}
    now = {i: str(people[i]['career']['uniformNumber']) if 'uniformNumber' in people[i]['career'] else None for i in org}
    new = {i: r['number'] for i, r in cards.items() if r['number'] and i in org and i not in CARD_ONLY}
    moved = {}
    for i, n in new.items():
        for j in [j for j in org if org[j] == org[i] and j not in new and now[j] == n]:
            used = {moved.get(k, new.get(k, now[k])) for k in org if org[k] == org[i] and k != j}
            raw = (kbo.get(j, {}).get('no') or '').replace('No.', '').strip()
            pick = ([raw] if raw.isdigit() else []) + [str(x) for x in FREE.get(org[i], []) + list(range(130, 199))]
            moved[j] = next(x for x in pick if x not in used)
            print('  밀려남', org[i], people[j]['nameKo'], n, '->', moved[j])
    for i, n in {**new, **moved}.items():
        if now[i] == n and (n[0] != '0' or isinstance(people[i]['career']['uniformNumber'], str)):
            continue
        if i in new:
            print('  맞춤', org[i], people[i]['nameKo'], now[i], '->', n)
        a = text.index('"id": "kbo:p%s"' % i)
        b = text.find('"id": "kbo:p', a + 5)
        part = text[a:b if b > 0 else len(text)]
        if now[i] is None:
            fixed, k = re.subn(r'("career": \{)', lambda m: m[1] + '"uniformNumber": %s, ' % as_json(n), part, count=1)
        else:
            fixed, k = re.subn(r'("uniformNumber": )("\d+"|\d+)', lambda m: m[1] + as_json(n), part, count=1)
        assert k == 1, i
        text = text[:a] + fixed + text[a + len(part):]
    with open(path, 'w', encoding='utf-8', newline='') as w:
        w.write(text)
    board = os.path.join(ROOT, 'data', 'ui', 'board', 'numbers.json')
    nums = {k: '0' if v == 0 else v for k, v in json.load(open(board, encoding='utf-8')).items()}
    nums.update({'kbo:p' + i: json.loads(as_json(n)) for i, n in {**new, **moved}.items()})
    with open(board, 'w', encoding='utf-8', newline='\n') as w:
        json.dump(dict(sorted(nums.items())), w, ensure_ascii=False, indent=0)


def main():
    kbo = json.load(open(sys.argv[1], encoding='utf-8'))
    rows, fresh = [], []
    for f in sorted(glob.glob(os.path.join(CARDS, '*', 'cards.json'))):
        for c in json.load(open(f, encoding='utf-8'))['cards']:
            pid = c['playerId'][len('kbo:p'):]
            row = {'cardId': c['cardId'], 'playerId': c['playerId'], 'nameKo': c['nameKo'], 'teamId': c['teamId'],
                   'season': c['season'], 'number': None, 'status': 'undecided'}
            if pid in LEGEND and c['series'] not in LIVE:
                row.update(number=LEGEND[pid], status='season')
            else:
                raw = (kbo.get(pid, {}).get('no') or '').replace('No.', '').strip() or None
                if pid in ASSIGNED:
                    row.update(number=ASSIGNED[pid], status='assigned')
                elif pid in NEW_2027:
                    row.update(number=NEW_2027[pid], status='2027')
                elif raw and pid not in MOVED and pid not in RETURNED:
                    row.update(number=raw, status='current')
                elif raw:
                    row['oldNumber'] = raw
            rows.append(row)
            if row['status'] == 'undecided' and (pid.startswith('99') or pid == '56464'):
                fresh.append({'pid': pid, 'foreign': pid < '990100'})
    # 새 외국인 -> 신인(지명 순서) 차례로 빈 번호
    order = sorted({(not c['foreign'], c['pid']) for c in fresh})
    taken = {(r['teamId'], r['number']) for r in rows if r['season'] == 2027 and r['number']}
    given = {}
    for _, pid in order:
        team = next(r['teamId'] for r in rows if r['playerId'] == 'kbo:p' + pid)
        n = next(str(n) for n in FREE[team[9:]] if (team, str(n)) not in taken)
        taken.add((team, n))
        given[pid] = n
    for r in rows:
        if r['playerId'][5:] in given:
            r.update(number=given[r['playerId'][5:]], status='free')
    note = ('카드 선수 등번호 기록 (2026-12-27 조사). status: season=카드 시즌에 단 번호, current=KBO 등록 번호, '
            '2027=2027년 새 번호, assigned=사용자가 정한 번호, free=신인·새 외국인에게 빈 번호를 차례로 준 것, undecided=아직 정해지지 않음(oldNumber 는 예전 번호). 번호는 글자 그대로 (0 과 00, 2 와 02 는 다름).')
    out = os.path.join(CARDS, 'uniform_numbers.json')
    with open(out, 'w', encoding='utf-8', newline='\n') as w:
        w.write('{\n "_note": %s,\n "numbers": [\n' % json.dumps(note, ensure_ascii=False))
        w.write(',\n'.join('  ' + json.dumps(r, ensure_ascii=False) for r in rows))
        w.write('\n ]\n}\n')
    print(len(rows), collections.Counter(r['status'] for r in rows))
    for label, key in (('확정 번호 중복', False), ('예전 번호까지 넣은 중복', True)):
        g = collections.defaultdict(dict)
        for r in rows:
            n = r['number'] or (r.get('oldNumber') if key else None)
            if r['season'] == 2027 and n:
                g[r['teamId'][9:], n][r['playerId']] = r['nameKo'] + ('' if r['number'] else '(예전)')
        print(label)
        for (t, n), v in sorted(g.items()):
            if len(v) > 1:
                print(' ', t, n, list(v.values()))
    print('미정', [(r['teamId'][9:], r['nameKo'], r.get('oldNumber')) for r in rows if r['status'] == 'undecided' and r['cardId'].split(':')[2] == 'live27'])
    print('빠진 과거', [r['nameKo'] for r in rows if r['season'] != 2027 and not r['number']])

    if '--apply' in sys.argv:
        apply(kbo, {r['playerId'][5:]: r for r in rows if r['season'] == 2027})


main()

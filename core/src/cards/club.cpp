#include "kbu/cards/club.hpp"

#include "kbu/domain/uniform.hpp"
#include "kbu/random/rng.hpp"

#include <yyjson.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

namespace kbu::cards {
namespace {

struct DocDeleter
{
    void operator()(yyjson_doc* doc) const { yyjson_doc_free(doc); }
};
struct MutDeleter
{
    void operator()(yyjson_mut_doc* doc) const { yyjson_mut_doc_free(doc); }
};
using DocPtr = std::unique_ptr<yyjson_doc, DocDeleter>;
using MutPtr = std::unique_ptr<yyjson_mut_doc, MutDeleter>;

Result<DocPtr> ReadJson(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::IoError, "파일을 열 수 없음: " + path.string());
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    yyjson_read_err err{};
    yyjson_doc* doc = yyjson_read_opts(text.data(), text.size(), YYJSON_READ_NOFLAG, nullptr, &err);
    if (doc == nullptr) {
        return MakeError(ErrorCode::ParseError, path.string() + ": " + err.msg);
    }
    return DocPtr(doc);
}

std::string Str(yyjson_val* obj, const char* key)
{
    const char* s = yyjson_get_str(yyjson_obj_get(obj, key));
    return s != nullptr ? std::string(s) : std::string();
}

int Int(yyjson_val* obj, const char* key)
{
    yyjson_val* v = yyjson_obj_get(obj, key);
    return yyjson_is_num(v) ? static_cast<int>(yyjson_get_num(v)) : 0;
}

Tier TierOf(std::string_view s)
{
    if (s == "normal") return Tier::Normal;
    if (s == "special") return Tier::Special;
    if (s == "rare") return Tier::Rare;
    if (s == "epic") return Tier::Epic;
    if (s == "legendary") return Tier::Legendary;
    return Tier::Base;
}

// 수비 자리를 채우기 어려운 순서
constexpr std::array<const char*, 8> kScarce = {"C", "SS", "2B", "CF", "3B", "RF", "LF", "1B"};

// 선발로 돌리기 좋은 정도: 0 SP, 1 체력이 되는 불펜, 2 나머지
int StartRank(const Card& c) { return c.Starts() ? 0 : c.stamina >= kStarterStamina ? 1 : 2; }

} // namespace

bool Card::CanPlay(std::string_view pos) const
{
    if (pos == "DH") {
        return !pitcher;
    }
    return std::any_of(positions.begin(), positions.end(), [pos](const auto& p) { return p.first == pos; });
}

const Card* Catalog::Find(std::string_view id) const
{
    const auto it = index.find(id);
    return it == index.end() ? nullptr : &cards[it->second];
}

Result<Catalog> Catalog::Load(const std::filesystem::path& packDir)
{
    const std::filesystem::path dir = packDir / "cards";
    auto head = ReadJson(dir / "series.json");
    if (!head) {
        return head.GetError();
    }
    Catalog out;
    yyjson_val* list = yyjson_obj_get(yyjson_doc_get_root(head.Value().get()), "series");
    std::size_t i = 0;
    std::size_t n = 0;
    yyjson_val* s = nullptr;
    yyjson_arr_foreach(list, i, n, s)
    {
        auto doc = ReadJson(dir / Str(s, "file"));
        if (!doc) {
            return doc.GetError();
        }
        yyjson_val* cards = yyjson_obj_get(yyjson_doc_get_root(doc.Value().get()), "cards");
        std::size_t j = 0;
        std::size_t m = 0;
        yyjson_val* c = nullptr;
        yyjson_arr_foreach(cards, j, m, c)
        {
            Card card;
            card.id = Str(c, "cardId");
            card.series = Str(c, "series");
            card.nameKo = Str(c, "nameKo");
            card.teamId = Str(c, "teamId");
            card.orgTeamId = Str(c, "orgTeamId");
            card.primaryPosition = Str(c, "primaryPosition");
            card.pitcherRole = Str(c, "pitcherRole");
            card.ovr = Int(c, "ovr");
            card.tier = TierOf(Str(c, "tier"));
            card.pitcher = Str(c, "role") == "pitcher";
            yyjson_val* pos = yyjson_obj_get(c, "positions");
            std::size_t k = 0;
            std::size_t l = 0;
            yyjson_val* key = nullptr;
            yyjson_val* val = nullptr;
            yyjson_obj_foreach(pos, k, l, key, val)
            {
                card.positions.emplace_back(yyjson_get_str(key), static_cast<int>(yyjson_get_num(val)));
            }
            if (yyjson_val* sell = yyjson_obj_get(c, "sellable"); yyjson_is_bool(sell)) {
                card.sellable = yyjson_get_bool(sell);
            }
            if (yyjson_val* got = yyjson_obj_get(c, "acquire"); yyjson_is_obj(got)) {
                card.acquireType = Str(got, "type");
                card.acquirePack = Str(got, "pack");
            }
            if (yyjson_val* col = yyjson_obj_get(c, "collection"); yyjson_is_obj(col)) {
                card.collectionType = Str(col, "type");
                card.collectionTeam = Str(col, "teamId");
            }
            if (yyjson_val* pit = yyjson_obj_get(c, "pitching"); yyjson_is_obj(pit)) {
                card.stamina = Int(pit, "STA");
            }
            card.throws = Str(c, "throws");
            card.bats = Str(c, "bats");
            card.birthDate = Str(c, "birthDate");
            auto Block = [&](const char* name, std::vector<std::pair<std::string, int>>& out) {
                yyjson_val* b = yyjson_obj_get(c, name);
                std::size_t bi = 0;
                std::size_t bn = 0;
                yyjson_val* bk = nullptr;
                yyjson_val* bv = nullptr;
                if (yyjson_is_obj(b)) {
                    yyjson_obj_foreach(b, bi, bn, bk, bv)
                    {
                        out.emplace_back(yyjson_get_str(bk), static_cast<int>(yyjson_get_num(bv)));
                    }
                }
            };
            Block("batting", card.batting);
            Block("pitching", card.pitching);
            if (yyjson_val* kmh = yyjson_obj_get(c, "fastballKmh"); yyjson_is_num(kmh)) {
                card.fastballKmh = yyjson_get_num(kmh);
            }
            if (yyjson_val* ars = yyjson_obj_get(c, "arsenal"); yyjson_is_arr(ars)) {
                std::size_t ai = 0;
                std::size_t an = 0;
                yyjson_val* a = nullptr;
                yyjson_arr_foreach(ars, ai, an, a)
                {
                    card.arsenal.emplace_back(Str(a, "type"), Int(a, "proficiency"));
                }
            }
            if (card.id.empty() || out.index.contains(card.id)) {
                return MakeError(ErrorCode::ValidationError, "카드 id 가 비었거나 겹침: " + card.id);
            }
            out.index.emplace(card.id, out.cards.size());
            out.cards.push_back(std::move(card));
        }
    }
    // 등번호 (없는 팩이면 모두 미배정)
    if (std::filesystem::exists(dir / "uniform_numbers.json")) {
        auto doc = ReadJson(dir / "uniform_numbers.json");
        if (!doc) {
            return doc.GetError();
        }
        yyjson_val* row = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(yyjson_doc_get_root(doc.Value().get()), "numbers"), i, n, row)
        {
            if (const auto it = out.index.find(Str(row, "cardId")); it != out.index.end()) {
                out.cards[it->second].uniform = std::max(domain::ParseUniform(Str(row, "number")), 0);
            }
        }
    }
    return out;
}

void GrantCard(Club& club, const std::string& cardId)
{
    ++club.owned[cardId];
    ++club.progress["nosell:" + cardId];
}

int NoSellCount(const Club& club, std::string_view cardId)
{
    const auto it = club.progress.find("nosell:" + std::string(cardId));
    return it == club.progress.end() ? 0 : it->second;
}

int SellableCount(const Club& club, std::string_view cardId)
{
    const auto it = club.owned.find(cardId);
    return it == club.owned.end() ? 0 : std::max(it->second - NoSellCount(club, cardId), 0);
}

std::string TeamAbbr(std::string_view text)
{
    std::string out;
    int count = 0;
    bool latin = false;
    for (std::size_t i = 0; i < text.size();) {
        const auto b = static_cast<unsigned char>(text[i]);
        const std::size_t len = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        if (i + len > text.size()) {
            break;
        }
        const std::string_view one = text.substr(i, len);
        i += len;
        const bool isLatin = len == 1 && ((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z'));
        const bool isHangul = len == 3 && one >= "가" && one <= "힣"; // 완성된 글자만 (UTF-8 은 글자 차례와 바이트 차례가 같다)
        if ((!isLatin && !isHangul) || (count > 0 && isLatin != latin)) {
            continue;
        }
        latin = isLatin;
        if (isLatin) {
            out += static_cast<char>(b >= 'a' ? b - 'a' + 'A' : b);
        }
        else {
            out += one;
        }
        if (++count == (latin ? 3 : 2)) {
            break;
        }
    }
    return out;
}

std::string AbbrOf(const Club& club)
{
    std::string s = TeamAbbr(club.abbr);
    if (s.empty()) {
        s = TeamAbbr(club.name);
    }
    return s.empty() ? std::string("내팀") : s;
}

Result<Club> StartClub(const Catalog& catalog, std::string_view orgTeamId, std::string name, std::uint32_t color, std::string stadium,
                       std::uint64_t seed)
{
    std::vector<const Card*> pool;   // 베이스·노말
    std::vector<const Card*> special;
    std::vector<const Card*> elsewhere; // 그 구단 스페셜이 5장보다 적을 때 채울 다른 구단 스페셜 (키움 3장)
    for (const Card& c : catalog.Cards()) {
        if (c.series != "live27") {
            continue;
        }
        if (c.orgTeamId != orgTeamId) {
            if (c.tier == Tier::Special) {
                elsewhere.push_back(&c);
            }
            continue;
        }
        if (c.tier == Tier::Special) {
            special.push_back(&c);
        }
        else if (c.tier <= Tier::Normal) {
            pool.push_back(&c);
        }
    }
    random::Rng rng(random::DeriveSeed(seed, "club.start"));
    auto Shuffle = [&rng](std::vector<const Card*>& v) {
        for (std::size_t i = v.size(); i > 1; --i) {
            std::swap(v[i - 1], v[rng.NextBelow(static_cast<std::uint32_t>(i))]);
        }
    };
    Shuffle(special);
    Shuffle(pool);
    Shuffle(elsewhere);
    special.insert(special.end(), elsewhere.begin(), elsewhere.end());
    if (special.size() < 5) {
        return MakeError(ErrorCode::ValidationError, "스페셜 카드가 5장보다 적음: " + std::string(orgTeamId));
    }
    std::vector<const Card*> chosen(special.begin(), special.begin() + 5);
    auto Count = [&chosen](bool pitcher) {
        return static_cast<int>(std::count_if(chosen.begin(), chosen.end(), [pitcher](const Card* c) { return c->pitcher == pitcher; }));
    };
    auto Take = [&](const Card* c) {
        chosen.push_back(c);
        pool.erase(std::find(pool.begin(), pool.end(), c));
    };
    // 수비 자리마다 한 사람은 있게, 선발 투수는 다섯은 있게
    for (const char* pos : kScarce) {
        const bool bCovered = std::any_of(chosen.begin(), chosen.end(), [pos](const Card* c) { return c->CanPlay(pos); });
        if (bCovered || Count(false) >= 14) {
            continue;
        }
        const auto it = std::find_if(pool.begin(), pool.end(), [pos](const Card* c) { return !c->pitcher && c->CanPlay(pos); });
        if (it != pool.end()) {
            Take(*it);
        }
    }
    // SP 가 모자란 구단은 체력이 되는 불펜 투수로 채운다
    for (const int rank : {0, 1}) {
        auto Fits = [rank](const Card* c) { return c->pitcher && StartRank(*c) <= rank; };
        while (Count(true) < 13 && std::count_if(chosen.begin(), chosen.end(), Fits) < 5) {
            const auto it = std::find_if(pool.begin(), pool.end(), Fits);
            if (it == pool.end()) {
                break;
            }
            Take(*it);
        }
    }
    // 남은 투수 자리는 불펜(RP·CP)부터
    while (Count(true) < 13) {
        const auto it = std::find_if(pool.begin(), pool.end(), [](const Card* c) { return c->Relieves(); });
        if (it == pool.end()) {
            break;
        }
        Take(*it);
    }
    for (const bool pitcher : {false, true}) {
        const int need = pitcher ? 13 : 14;
        while (Count(pitcher) < need) {
            const auto it = std::find_if(pool.begin(), pool.end(), [pitcher](const Card* c) { return c->pitcher == pitcher; });
            if (it == pool.end()) {
                return MakeError(ErrorCode::ValidationError, std::string(pitcher ? "투수" : "타자") + " 카드가 모자람: " + std::string(orgTeamId));
            }
            Take(*it);
        }
    }
    Club club;
    club.name = std::move(name);
    club.color = color;
    club.stadium = std::move(stadium);
    club.startTeam = std::string(orgTeamId);
    club.seed = seed;
    for (const Card* c : chosen) {
        ++club.owned[c->id];
    }
    club.packs["normal"] = 10; // 시작 팩 (docs/31 §8)
    club.coins = kStartCoins;
    club.lineup = AutoLineup(catalog, club);
    return club;
}

Lineup AutoLineup(const Catalog& catalog, const Club& club)
{
    std::vector<const Card*> bats;
    std::vector<const Card*> arms;
    for (const auto& [id, count] : club.owned) {
        if (const Card* c = count > 0 ? catalog.Find(id) : nullptr) {
            (c->pitcher ? arms : bats).push_back(c);
        }
    }
    auto Better = [](const Card* a, const Card* b) { return a->ovr != b->ovr ? a->ovr > b->ovr : a->id < b->id; };
    std::sort(bats.begin(), bats.end(), Better);
    std::sort(arms.begin(), arms.end(), Better);

    // 같은 선수의 카드 두 장이 함께 나가지 않게 (선수 id 는 카드 id 끝의 p번호)
    auto Player = [](const Card* c) { return c->id.substr(c->id.rfind(':') + 1); };
    std::set<std::string> used;
    Lineup out;
    std::array<const Card*, 9> field{};
    for (const char* pos : kScarce) {
        const std::size_t slot = static_cast<std::size_t>(std::find_if(kFieldSpots.begin(), kFieldSpots.end(), [pos](const char* s) { return std::string_view(s) == pos; }) - kFieldSpots.begin());
        const Card* best = nullptr;
        int bestValue = -1;
        for (const Card* c : bats) {
            if (used.contains(Player(c)) || !c->CanPlay(pos)) {
                continue;
            }
            int prof = 0;
            for (const auto& [p, v] : c->positions) {
                prof = p == pos ? v : prof;
            }
            const int value = c->ovr * 2 + prof / 4;
            if (value > bestValue) {
                bestValue = value;
                best = c;
            }
        }
        if (best == nullptr) { // 그 자리를 볼 사람이 없으면 남은 사람 중 가장 좋은 사람
            const auto it = std::find_if(bats.begin(), bats.end(), [&](const Card* c) { return !used.contains(Player(c)); });
            best = it != bats.end() ? *it : nullptr;
        }
        if (best != nullptr) {
            used.insert(Player(best));
            field[slot] = best;
        }
    }
    if (const auto it = std::find_if(bats.begin(), bats.end(), [&](const Card* c) { return !used.contains(Player(c)); }); it != bats.end()) {
        used.insert(Player(*it));
        field[8] = *it; // 지명타자
    }
    // 타순: 가장 좋은 타자를 3·4번, 그다음을 2·5·1번에
    std::array<std::size_t, 9> who{};
    for (std::size_t i = 0; i < 9; ++i) {
        who[i] = i;
    }
    std::sort(who.begin(), who.end(), [&field](std::size_t a, std::size_t b) {
        const int x = field[a] != nullptr ? field[a]->ovr : -1;
        const int y = field[b] != nullptr ? field[b]->ovr : -1;
        return x != y ? x > y : a < b;
    });
    constexpr std::array<std::size_t, 9> kOrder = {2, 3, 1, 4, 0, 5, 6, 7, 8}; // 실력 순위 → 타순 자리
    for (std::size_t rank = 0; rank < 9; ++rank) {
        const Card* c = field[who[rank]];
        out.order[kOrder[rank]] = c != nullptr ? c->id : std::string();
        out.spot[kOrder[rank]] = kFieldSpots[who[rank]];
    }
    std::size_t b = 0;
    for (const Card* c : bats) {
        if (b < out.bench.size() && !used.contains(Player(c))) {
            used.insert(Player(c));
            out.bench[b++] = c->id;
        }
    }
    std::vector<const Card*> starters;
    for (const int rank : {0, 1, 2}) { // SP 먼저, 모자라면 체력이 되는 불펜, 그래도 모자라면 남은 투수
        for (const Card* c : arms) {
            if (StartRank(*c) == rank && starters.size() < 5 && !used.contains(Player(c))) {
                used.insert(Player(c));
                starters.push_back(c);
            }
        }
    }
    for (std::size_t i = 0; i < starters.size(); ++i) {
        out.rotation[i] = starters[i]->id;
    }
    // 불펜 자리: 0 롱릴리프(체력 높은 투수), 1~4 중간, 5·6 셋업, 7 마무리(OVR 가장 높은 투수)
    // RP 와 CP 는 가리지 않고 OVR 순. 남은 SP 는 불펜 투수가 모자랄 때만 뒤에 붙인다
    std::vector<const Card*> pen;
    for (const bool starter : {false, true}) {
        for (const Card* c : arms) {
            if (c->Starts() == starter && pen.size() < out.bullpen.size() && !used.contains(Player(c))) {
                used.insert(Player(c));
                pen.push_back(c);
            }
        }
    }
    std::vector<const Card*> rest(pen.begin() + std::min<std::size_t>(pen.size(), 3), pen.end());
    std::stable_sort(rest.begin(), rest.end(), [](const Card* x, const Card* y) { return x->stamina > y->stamina; });
    std::size_t r = 0;
    for (const Card* c : rest) {
        out.bullpen[r++] = c->id;
    }
    for (std::size_t k = std::min<std::size_t>(pen.size(), 3); k-- > 0;) {
        out.bullpen[r++] = pen[k]->id;
    }
    return out;
}

std::vector<std::string> CheckLineup(const Catalog& catalog, const Club& club)
{
    std::vector<std::string> out;
    const Lineup& L = club.lineup;
    std::map<std::string, int> uses;
    std::set<std::string> players;
    auto Look = [&](const std::string& id, bool pitcher, const char* where) -> const Card* {
        if (id.empty()) {
            out.push_back(std::string(where) + " 자리가 비었습니다");
            return nullptr;
        }
        const Card* c = catalog.Find(id);
        if (c == nullptr) {
            out.push_back(std::string(where) + ": 없는 카드입니다");
            return nullptr;
        }
        const auto have = club.owned.find(id);
        if (have == club.owned.end() || ++uses[id] > have->second) {
            out.push_back(c->nameKo + ": 가진 카드보다 많이 넣었습니다");
        }
        if (!players.insert(c->id.substr(c->id.rfind(':') + 1)).second) {
            out.push_back(c->nameKo + ": 같은 선수가 두 번 들어갔습니다");
        }
        if (c->pitcher != pitcher) {
            out.push_back(c->nameKo + (pitcher ? ": 투수 자리에 타자를 넣었습니다" : ": 타자 자리에 투수를 넣었습니다"));
        }
        return c;
    };
    std::set<std::string> spots;
    for (std::size_t i = 0; i < 9; ++i) {
        Look(L.order[i], false, "타순");
        if (!spots.insert(L.spot[i]).second) {
            out.push_back(L.spot[i] + " 자리에 두 사람이 섰습니다");
        }
    }
    if (spots.size() == 9 && std::any_of(kFieldSpots.begin(), kFieldSpots.end(), [&spots](const char* s) { return !spots.contains(s); })) {
        out.push_back("수비 자리가 모두 채워지지 않았습니다");
    }
    for (const std::string& id : L.bench) {
        Look(id, false, "후보");
    }
    for (const std::string& id : L.rotation) {
        Look(id, true, "선발 투수");
    }
    for (const std::string& id : L.bullpen) {
        Look(id, true, "불펜");
    }
    return out;
}

double TeamScore(const Catalog& catalog, const Lineup& lineup)
{
    auto Ovr = [&catalog](const std::string& id) {
        const Card* c = catalog.Find(id);
        return c != nullptr ? c->ovr : 0;
    };
    double sum = 0.0;
    for (const std::string& id : lineup.order) {
        sum += Ovr(id);
    }
    for (const std::string& id : lineup.rotation) {
        sum += Ovr(id);
    }
    std::array<int, 8> pen{};
    for (std::size_t i = 0; i < pen.size(); ++i) {
        pen[i] = Ovr(lineup.bullpen[i]);
    }
    std::sort(pen.begin(), pen.end(), std::greater<>());
    for (std::size_t i = 0; i < 4; ++i) {
        sum += pen[i];
    }
    return sum / 18.0;
}

Status SaveClub(const std::filesystem::path& file, const Club& club)
{
    MutPtr doc(yyjson_mut_doc_new(nullptr));
    yyjson_mut_doc* d = doc.get();
    yyjson_mut_val* root = yyjson_mut_obj(d);
    yyjson_mut_doc_set_root(d, root);
    yyjson_mut_obj_add_int(d, root, "version", 1);
    yyjson_mut_obj_add_strcpy(d, root, "name", club.name.c_str());
    yyjson_mut_obj_add_strcpy(d, root, "abbr", club.abbr.c_str());
    yyjson_mut_obj_add_uint(d, root, "color", club.color);
    yyjson_mut_obj_add_strcpy(d, root, "stadium", club.stadium.c_str());
    yyjson_mut_obj_add_strcpy(d, root, "startTeam", club.startTeam.c_str());
    yyjson_mut_obj_add_strcpy(d, root, "seed", std::to_string(club.seed).c_str());
    yyjson_mut_obj_add_int(d, root, "coins", club.coins);
    yyjson_mut_obj_add_int(d, root, "xp", club.xp);
    yyjson_mut_obj_add_int(d, root, "difficulty", club.difficulty);
    yyjson_mut_obj_add_int(d, root, "opened", club.opened);
    yyjson_mut_val* owned = yyjson_mut_obj_add_obj(d, root, "owned");
    for (const auto& [id, count] : club.owned) {
        yyjson_mut_obj_add_int(d, owned, yyjson_mut_strcpy(d, id.c_str())->uni.str, count);
    }
    yyjson_mut_val* packs = yyjson_mut_obj_add_obj(d, root, "packs");
    for (const auto& [id, count] : club.packs) {
        yyjson_mut_obj_add_int(d, packs, yyjson_mut_strcpy(d, id.c_str())->uni.str, count);
    }
    yyjson_mut_val* cleared = yyjson_mut_obj_add_obj(d, root, "cleared");
    for (const auto& [id, stage] : club.cleared) {
        yyjson_mut_obj_add_int(d, cleared, yyjson_mut_strcpy(d, id.c_str())->uni.str, stage);
    }
    yyjson_mut_obj_add_int(d, root, "games", club.games);
    yyjson_mut_obj_add_int(d, root, "wins", club.wins);
    yyjson_mut_obj_add_int(d, root, "rotationSlot", club.rotationSlot);
    yyjson_mut_val* progress = yyjson_mut_obj_add_obj(d, root, "progress");
    for (const auto& [id, count] : club.progress) {
        yyjson_mut_obj_add_int(d, progress, yyjson_mut_strcpy(d, id.c_str())->uni.str, count);
    }
    yyjson_mut_obj_add_int(d, root, "marketDay", club.marketDay);
    auto AddTrades = [d, root](const char* key, const auto& list) {
        yyjson_mut_val* arr = yyjson_mut_obj_add_arr(d, root, key);
        for (const auto& o : list) {
            yyjson_mut_val* one = yyjson_mut_arr_add_obj(d, arr);
            yyjson_mut_obj_add_strcpy(d, one, "card", o.card.c_str());
            yyjson_mut_obj_add_bool(d, one, "buy", o.buy);
            yyjson_mut_obj_add_int(d, one, "price", o.price);
            yyjson_mut_obj_add_int(d, one, "day", o.day);
        }
    };
    AddTrades("orders", club.orders);
    AddTrades("deals", club.deals);
    yyjson_mut_val* lineup = yyjson_mut_obj_add_obj(d, root, "lineup");
    auto Add = [d, lineup](const char* key, const auto& list) {
        yyjson_mut_val* arr = yyjson_mut_obj_add_arr(d, lineup, key);
        for (const std::string& s : list) {
            yyjson_mut_arr_add_strcpy(d, arr, s.c_str());
        }
    };
    Add("order", club.lineup.order);
    Add("spot", club.lineup.spot);
    Add("bench", club.lineup.bench);
    Add("rotation", club.lineup.rotation);
    Add("bullpen", club.lineup.bullpen);
    yyjson_mut_obj_add_int(d, root, "leagues", club.leagues);
    yyjson_mut_obj_add_int(d, root, "showdowns", club.showdowns);
    if (const ShowdownRun& sd = club.showdown; sd.active) {
        yyjson_mut_val* sv = yyjson_mut_obj_add_obj(d, root, "showdown");
        yyjson_mut_obj_add_strcpy(d, sv, "id", sd.id.c_str());
        yyjson_mut_obj_add_strcpy(d, sv, "seed", std::to_string(sd.seed).c_str());
        yyjson_mut_val* spots = yyjson_mut_obj_add_arr(d, sv, "spot");
        yyjson_mut_val* drafted = yyjson_mut_obj_add_arr(d, sv, "drafted");
        for (std::size_t k = 0; k < sd.spot.size(); ++k) {
            yyjson_mut_arr_add_strcpy(d, spots, sd.spot[k].c_str());
            yyjson_mut_arr_add_bool(d, drafted, sd.drafted[k]);
        }
        yyjson_mut_obj_add_int(d, sv, "picks", sd.picks);
        yyjson_mut_obj_add_int(d, sv, "draws", sd.draws);
        yyjson_mut_obj_add_int(d, sv, "stage", sd.stage);
        yyjson_mut_obj_add_int(d, sv, "won", sd.won);
        yyjson_mut_obj_add_bool(d, sv, "choosing", sd.choosing);
        yyjson_mut_obj_add_int(d, sv, "bonus", sd.bonus);
        yyjson_mut_val* perks = yyjson_mut_obj_add_arr(d, sv, "perks");
        for (const auto& [key, add] : sd.perks) {
            yyjson_mut_val* one = yyjson_mut_arr_add_arr(d, perks);
            yyjson_mut_arr_add_strcpy(d, one, key.c_str());
            yyjson_mut_arr_add_int(d, one, add);
        }
    }
    const League& lg = club.league;
    if (lg.active || lg.finished) {
        yyjson_mut_val* lv = yyjson_mut_obj_add_obj(d, root, "league");
        yyjson_mut_obj_add_bool(d, lv, "active", lg.active);
        yyjson_mut_obj_add_bool(d, lv, "finished", lg.finished);
        yyjson_mut_obj_add_int(d, lv, "length", lg.length);
        yyjson_mut_obj_add_int(d, lv, "innings", lg.innings);
        yyjson_mut_obj_add_strcpy(d, lv, "seed", std::to_string(lg.seed).c_str());
        yyjson_mut_obj_add_int(d, lv, "round", lg.round);
        yyjson_mut_obj_add_int(d, lv, "phase", lg.phase);
        yyjson_mut_obj_add_int(d, lv, "place", lg.place);
        yyjson_mut_val* teams = yyjson_mut_obj_add_arr(d, lv, "teams");
        for (const LeagueTeam& t : lg.teams) {
            yyjson_mut_val* tv = yyjson_mut_arr_add_obj(d, teams);
            yyjson_mut_obj_add_strcpy(d, tv, "org", t.org.c_str());
            yyjson_mut_obj_add_strcpy(d, tv, "name", t.nameKo.c_str());
            yyjson_mut_obj_add_real(d, tv, "score", t.score);
            yyjson_mut_obj_add_int(d, tv, "w", t.wins);
            yyjson_mut_obj_add_int(d, tv, "l", t.losses);
            yyjson_mut_obj_add_int(d, tv, "t", t.ties);
            yyjson_mut_obj_add_int(d, tv, "rf", t.runsFor);
            yyjson_mut_obj_add_int(d, tv, "ra", t.runsAgainst);
            yyjson_mut_obj_add_int(d, tv, "slot", t.rotationSlot);
            yyjson_mut_val* rest = yyjson_mut_obj_add_obj(d, tv, "rest");
            for (const auto& [id, n] : t.rest) {
                yyjson_mut_obj_add_int(d, rest, yyjson_mut_strcpy(d, id.c_str())->uni.str, n);
            }
            yyjson_mut_val* tl = yyjson_mut_obj_add_obj(d, tv, "lineup");
            auto AddL = [d, tl](const char* key, const auto& list) {
                yyjson_mut_val* arr = yyjson_mut_obj_add_arr(d, tl, key);
                for (const std::string& s : list) {
                    yyjson_mut_arr_add_strcpy(d, arr, s.c_str());
                }
            };
            AddL("order", t.lineup.order);
            AddL("spot", t.lineup.spot);
            AddL("bench", t.lineup.bench);
            AddL("rotation", t.lineup.rotation);
            AddL("bullpen", t.lineup.bullpen);
        }
        yyjson_mut_val* games = yyjson_mut_obj_add_arr(d, lv, "schedule");
        for (const LeagueGame& g : lg.schedule) {
            yyjson_mut_val* gv = yyjson_mut_arr_add_arr(d, games);
            for (const int v : {g.round, g.away, g.home, g.played ? 1 : 0, g.awayRuns, g.homeRuns}) {
                yyjson_mut_arr_add_int(d, gv, v);
            }
        }
        yyjson_mut_val* standing = yyjson_mut_obj_add_arr(d, lv, "standing");
        for (const int t : lg.standing) {
            yyjson_mut_arr_add_int(d, standing, t);
        }
        yyjson_mut_val* series = yyjson_mut_obj_add_arr(d, lv, "series");
        for (const LeagueSeries& sr : lg.series) {
            yyjson_mut_val* sv = yyjson_mut_arr_add_arr(d, series);
            for (const int v : {sr.high, sr.low, sr.need, sr.highWins, sr.lowWins, sr.played, sr.bonus}) {
                yyjson_mut_arr_add_int(d, sv, v);
            }
        }
        yyjson_mut_obj_add_int(d, lv, "post", 2); // 포스트시즌 방식: 2 = 5팀 사다리 (없으면 예전 4팀 준결승·결승)
    }
    const Conquest& cq = club.conquest;
    if (cq.active || cq.maps > 0) {
        yyjson_mut_val* cv = yyjson_mut_obj_add_obj(d, root, "conquest");
        yyjson_mut_obj_add_bool(d, cv, "active", cq.active);
        yyjson_mut_obj_add_int(d, cv, "turn", cq.turn);
        yyjson_mut_obj_add_int(d, cv, "phase", static_cast<int>(cq.phase));
        yyjson_mut_obj_add_int(d, cv, "me", cq.me);
        yyjson_mut_obj_add_int(d, cv, "place", cq.toPlace);
        yyjson_mut_obj_add_int(d, cv, "maps", cq.maps);
        yyjson_mut_obj_add_strcpy(d, cv, "seed", std::to_string(cq.seed).c_str());
        yyjson_mut_val* bv = yyjson_mut_obj_add_arr(d, cv, "battle");
        yyjson_mut_arr_add_int(d, bv, cq.battle.from);
        yyjson_mut_arr_add_int(d, bv, cq.battle.to);
        yyjson_mut_arr_add_int(d, bv, cq.battle.send);
        yyjson_mut_val* ov = yyjson_mut_obj_add_arr(d, cv, "owner");
        for (const int o : cq.owner) {
            yyjson_mut_arr_add_int(d, ov, o);
        }
        yyjson_mut_val* fv = yyjson_mut_obj_add_arr(d, cv, "fans");
        for (const int f : cq.fans) {
            yyjson_mut_arr_add_int(d, fv, f);
        }
    }
    std::size_t len = 0;
    char* text = yyjson_mut_write(d, YYJSON_WRITE_PRETTY, &len);
    if (text == nullptr) {
        return MakeError(ErrorCode::Internal, "저장 내용을 만들지 못함");
    }
    // 새 파일에 쓴 뒤 바꿔 끼워, 쓰다가 꺼져도 예전 저장은 남는다
    const std::filesystem::path temp = file.string() + ".tmp";
    {
        std::ofstream outFile(temp, std::ios::binary | std::ios::trunc);
        outFile.write(text, static_cast<std::streamsize>(len));
        free(text);
        if (!outFile) {
            return MakeError(ErrorCode::IoError, "저장하지 못함: " + temp.string());
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, file, ec);
    if (ec) {
        return MakeError(ErrorCode::IoError, "저장 파일을 바꾸지 못함: " + file.string());
    }
    return Status::Success();
}

Result<Club> LoadClub(const std::filesystem::path& file)
{
    auto doc = ReadJson(file);
    if (!doc) {
        return doc.GetError();
    }
    yyjson_val* root = yyjson_doc_get_root(doc.Value().get());
    Club club;
    club.name = Str(root, "name");
    club.abbr = Str(root, "abbr");
    club.color = static_cast<std::uint32_t>(yyjson_get_uint(yyjson_obj_get(root, "color")));
    club.stadium = Str(root, "stadium");
    club.startTeam = Str(root, "startTeam");
    club.seed = std::strtoull(Str(root, "seed").c_str(), nullptr, 10);
    club.coins = yyjson_get_sint(yyjson_obj_get(root, "coins"));
    club.xp = yyjson_get_sint(yyjson_obj_get(root, "xp"));
    club.difficulty = yyjson_obj_get(root, "difficulty") != nullptr ? std::clamp(Int(root, "difficulty"), 0, 4) : 2; // 예전 저장은 올스타
    club.opened = yyjson_get_sint(yyjson_obj_get(root, "opened"));
    std::size_t i = 0;
    std::size_t n = 0;
    yyjson_val* key = nullptr;
    yyjson_val* val = nullptr;
    yyjson_obj_foreach(yyjson_obj_get(root, "owned"), i, n, key, val)
    {
        club.owned[yyjson_get_str(key)] = static_cast<int>(yyjson_get_sint(val));
    }
    yyjson_obj_foreach(yyjson_obj_get(root, "packs"), i, n, key, val)
    {
        club.packs[yyjson_get_str(key)] = static_cast<int>(yyjson_get_sint(val));
    }
    yyjson_obj_foreach(yyjson_obj_get(root, "cleared"), i, n, key, val)
    {
        club.cleared[yyjson_get_str(key)] = static_cast<int>(yyjson_get_sint(val));
    }
    club.games = Int(root, "games");
    club.wins = Int(root, "wins");
    club.rotationSlot = Int(root, "rotationSlot");
    // 8칸 XP 길 때의 "받음"(got:xp1:0 … 7, 칸 순서)은 그 칸의 XP 로 옮긴다 (박민 1만 5천 → 2만 2천 5백, 비벤스 21만 → 20만)
    static constexpr int kOldXpSteps[] = {22500, 55000, 100000, 140000, 200000, 275000, 400000, 500000};
    yyjson_obj_foreach(yyjson_obj_get(root, "progress"), i, n, key, val)
    {
        std::string id = yyjson_get_str(key);
        if (id.size() == 9 && id.rfind("got:xp1:", 0) == 0 && id[8] >= '0' && id[8] <= '7') {
            id = "got:xp1:x" + std::to_string(kOldXpSteps[id[8] - '0']);
        }
        club.progress[id] = static_cast<int>(yyjson_get_sint(val));
    }
    club.marketDay = Int(root, "marketDay");
    auto ReadTrades = [root](const char* key, auto& list) {
        yyjson_val* arr = yyjson_obj_get(root, key);
        std::size_t k = 0;
        std::size_t m = 0;
        yyjson_val* one = nullptr;
        yyjson_arr_foreach(arr, k, m, one)
        {
            auto& o = list.emplace_back();
            o.card = Str(one, "card");
            o.buy = yyjson_get_bool(yyjson_obj_get(one, "buy"));
            o.price = yyjson_get_sint(yyjson_obj_get(one, "price"));
            o.day = Int(one, "day");
        }
    };
    ReadTrades("orders", club.orders);
    ReadTrades("deals", club.deals);
    yyjson_val* lineup = yyjson_obj_get(root, "lineup");
    auto Read = [lineup](const char* name, auto& list) {
        yyjson_val* arr = yyjson_obj_get(lineup, name);
        for (std::size_t k = 0; k < list.size(); ++k) {
            const char* s = yyjson_get_str(yyjson_arr_get(arr, k));
            list[k] = s != nullptr ? s : "";
        }
    };
    Read("order", club.lineup.order);
    Read("spot", club.lineup.spot);
    Read("bench", club.lineup.bench);
    Read("rotation", club.lineup.rotation);
    Read("bullpen", club.lineup.bullpen);
    club.leagues = Int(root, "leagues");
    club.showdowns = Int(root, "showdowns");
    if (yyjson_val* sv = yyjson_obj_get(root, "showdown"); yyjson_is_obj(sv)) {
        ShowdownRun& sd = club.showdown;
        sd.active = true;
        sd.id = Str(sv, "id");
        sd.seed = std::strtoull(Str(sv, "seed").c_str(), nullptr, 10);
        for (std::size_t k = 0; k < sd.spot.size(); ++k) {
            const char* id = yyjson_get_str(yyjson_arr_get(yyjson_obj_get(sv, "spot"), k));
            sd.spot[k] = id != nullptr ? id : "";
            sd.drafted[k] = yyjson_get_bool(yyjson_arr_get(yyjson_obj_get(sv, "drafted"), k));
        }
        sd.picks = Int(sv, "picks");
        sd.draws = Int(sv, "draws");
        sd.stage = Int(sv, "stage");
        sd.won = Int(sv, "won");
        sd.choosing = yyjson_get_bool(yyjson_obj_get(sv, "choosing"));
        sd.bonus = Int(sv, "bonus");
        std::size_t k = 0;
        std::size_t m = 0;
        yyjson_val* one = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(sv, "perks"), k, m, one)
        {
            const char* perk = yyjson_get_str(yyjson_arr_get(one, 0));
            sd.perks.emplace_back(perk != nullptr ? perk : "", static_cast<int>(yyjson_get_sint(yyjson_arr_get(one, 1))));
        }
    }
    if (yyjson_val* lv = yyjson_obj_get(root, "league"); yyjson_is_obj(lv)) {
        League& lg = club.league;
        lg.active = yyjson_get_bool(yyjson_obj_get(lv, "active"));
        lg.finished = yyjson_get_bool(yyjson_obj_get(lv, "finished"));
        lg.length = Int(lv, "length");
        lg.innings = Int(lv, "innings");
        lg.seed = std::strtoull(Str(lv, "seed").c_str(), nullptr, 10);
        lg.round = Int(lv, "round");
        lg.phase = Int(lv, "phase");
        lg.place = Int(lv, "place");
        std::size_t k = 0;
        std::size_t m = 0;
        yyjson_val* one = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(lv, "teams"), k, m, one)
        {
            LeagueTeam& t = lg.teams.emplace_back();
            t.org = Str(one, "org");
            t.nameKo = Str(one, "name");
            t.score = yyjson_get_num(yyjson_obj_get(one, "score"));
            t.wins = Int(one, "w");
            t.losses = Int(one, "l");
            t.ties = Int(one, "t");
            t.runsFor = Int(one, "rf");
            t.runsAgainst = Int(one, "ra");
            t.rotationSlot = Int(one, "slot");
            std::size_t a = 0;
            std::size_t b = 0;
            yyjson_val* rk = nullptr;
            yyjson_val* rv = nullptr;
            yyjson_obj_foreach(yyjson_obj_get(one, "rest"), a, b, rk, rv)
            {
                t.rest[yyjson_get_str(rk)] = static_cast<int>(yyjson_get_sint(rv));
            }
            yyjson_val* tl = yyjson_obj_get(one, "lineup");
            auto ReadL = [tl](const char* name, auto& list) {
                yyjson_val* arr = yyjson_obj_get(tl, name);
                for (std::size_t q = 0; q < list.size(); ++q) {
                    const char* s = yyjson_get_str(yyjson_arr_get(arr, q));
                    list[q] = s != nullptr ? s : "";
                }
            };
            ReadL("order", t.lineup.order);
            ReadL("spot", t.lineup.spot);
            ReadL("bench", t.lineup.bench);
            ReadL("rotation", t.lineup.rotation);
            ReadL("bullpen", t.lineup.bullpen);
        }
        auto At = [](yyjson_val* arr, std::size_t q) { return static_cast<int>(yyjson_get_sint(yyjson_arr_get(arr, q))); };
        yyjson_arr_foreach(yyjson_obj_get(lv, "schedule"), k, m, one)
        {
            lg.schedule.push_back(LeagueGame{At(one, 0), At(one, 1), At(one, 2), At(one, 3) != 0, At(one, 4), At(one, 5)});
        }
        yyjson_arr_foreach(yyjson_obj_get(lv, "standing"), k, m, one)
        {
            lg.standing.push_back(static_cast<int>(yyjson_get_sint(one)));
        }
        yyjson_arr_foreach(yyjson_obj_get(lv, "series"), k, m, one)
        {
            LeagueSeries& sr = lg.series.emplace_back();
            sr.high = At(one, 0);
            sr.low = At(one, 1);
            sr.need = At(one, 2);
            sr.highWins = At(one, 3);
            sr.lowWins = At(one, 4);
            sr.played = At(one, 5);
            sr.bonus = At(one, 6);
        }
        if (Int(lv, "post") < 2 && lg.phase >= 1) { // 예전 4팀 방식으로 저장된 리그
            if (lg.phase >= 3) {
                lg.phase = 5; // 끝난 리그는 그대로 (순위·보상은 이미 정해짐)
            }
            else if (lg.standing.size() >= 5) { // 포스트시즌 중이면 정규시즌 순위로 사다리를 처음부터
                lg.series.clear();
                LeagueSeries wc;
                wc.high = lg.standing[3];
                wc.low = lg.standing[4];
                wc.need = 2;
                wc.bonus = 1;
                wc.highWins = 1;
                lg.series.push_back(wc);
                lg.phase = 1;
            }
        }
        if (lg.teams.size() != 10 && (lg.active || lg.finished)) {
            club.league = League{}; // 깨진 리그는 버린다 (클럽은 그대로)
        }
    }
    if (yyjson_val* cv = yyjson_obj_get(root, "conquest"); yyjson_is_obj(cv)) {
        Conquest& cq = club.conquest;
        cq.active = yyjson_get_bool(yyjson_obj_get(cv, "active"));
        cq.turn = Int(cv, "turn");
        cq.phase = static_cast<ConquestPhase>(std::clamp(Int(cv, "phase"), 0, 2));
        cq.me = Int(cv, "me");
        cq.toPlace = Int(cv, "place");
        cq.maps = Int(cv, "maps");
        cq.seed = std::strtoull(Str(cv, "seed").c_str(), nullptr, 10);
        auto Ints = [](yyjson_val* arr) {
            std::vector<int> v;
            std::size_t k = 0;
            std::size_t m = 0;
            yyjson_val* one = nullptr;
            yyjson_arr_foreach(arr, k, m, one)
            {
                v.push_back(static_cast<int>(yyjson_get_sint(one)));
            }
            return v;
        };
        const std::vector<int> b = Ints(yyjson_obj_get(cv, "battle"));
        if (b.size() == 3) {
            cq.battle = ConquestBattle{b[0], b[1], b[2]};
        }
        cq.owner = Ints(yyjson_obj_get(cv, "owner"));
        cq.fans = Ints(yyjson_obj_get(cv, "fans"));
        if (cq.owner.size() != cq.fans.size() || cq.owner.empty()) {
            const int maps = cq.maps;
            cq = Conquest{}; // 깨진 지도는 버린다
            cq.maps = maps;
        }
    }
    if (club.name.empty() || club.owned.empty()) {
        return MakeError(ErrorCode::ParseError, "다이아몬드 클럽 저장이 비었음: " + file.string());
    }
    return club;
}

} // namespace kbu::cards

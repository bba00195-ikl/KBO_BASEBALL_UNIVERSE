#include "kbu/cards/club_showdown.hpp"

#include "kbu/random/rng.hpp"

#include <algorithm>
#include <set>

namespace kbu::cards {

namespace {

GameReward Prize(std::int64_t coins, std::int64_t xp, const char* pack, int packCount)
{
    GameReward r;
    r.coins = coins;
    r.xp = xp;
    r.pack = pack;
    r.packCount = packCount;
    return r;
}

std::string Person(const std::string& cardId)
{
    return cardId.substr(cardId.rfind(':') + 1);
}

std::string Key(const ShowdownDef& def)
{
    return "sd:" + def.id;
}

bool LiveHitter(const Card& c)
{
    return c.series == "live27" && !c.pitcher;
}

// 쇼다운 상대가 쓰는 야수 (드래프트에서 뺀다)
std::set<std::string> OppPeople(const Catalog& catalog, const ShowdownDef& def)
{
    std::set<std::string> out;
    for (const std::string& id : ShowdownOpponent(catalog, def, 0).lineup.order) {
        out.insert(Person(id));
    }
    return out;
}

// 드래프트 후보 등급 비율 (스타터: 노말 40 · 스페셜 35 · 레어 20 · 에픽 5)
constexpr Tier kDraftTiers[] = {Tier::Normal, Tier::Special, Tier::Rare, Tier::Epic};
constexpr double kDraftWeights[] = {0.40, 0.35, 0.20, 0.05};

struct PerkDef
{
    const char* nameKo;
    std::vector<std::pair<std::string, int>> add;
};

const std::vector<PerkDef>& Perks()
{
    // 상대 에픽 투수가 모두 우투라 좌투 상대 혜택은 두지 않는다
    static const std::vector<PerkDef> list = {
        {"컨택 +5", {{"CON", 5}}},
        {"파워 +5", {{"POW", 5}}},
        {"선구안 +6", {{"EYE", 6}, {"DIS", 6}}},
        {"주루 +8", {{"SPD", 8}, {"BRS", 8}, {"STL", 8}}},
        {"우투 상대 +4", {{"CON_R", 4}, {"POW_R", 4}}},
    };
    return list;
}

} // namespace

const std::vector<ShowdownDef>& Showdowns()
{
    static const std::vector<ShowdownDef> list = [] {
        std::vector<ShowdownDef> v;
        ShowdownDef s;
        s.id = "starter";
        s.nameKo = "스타터 쇼다운";
        s.rule = "상대 투수·수비는 라이브 에픽 이상";
        s.firstPicks = 5;
        // 목표는 자동 결과 승률로 맞췄다 (평균 OVR 68 타선 기준 약 48 · 35 · 40 · 27%, 보스는 보너스 없이 7%:
        // 더쇼처럼 관문에서 모은 보너스 점수가 있어야 이길 만하다. 보너스 3점이면 1점만 내면 된다 · 약 46%)
        s.stages = {
            {"중간 보스 1", "kbo:card:live27:p55633", 9, 1, false},  // 올러 85
            {"중간 보스 2", "kbo:card:live27:p50030", 12, 2, false}, // 소형준 86
            {"중간 보스 3", "kbo:card:live27:p56801", 15, 2, false}, // 아빌라 86
            {"중간 보스 4", "kbo:card:live27:p64001", 15, 3, false}, // 고영표 88
            {"최종 보스", "kbo:card:live27:p68220", 18, 3, true},   // 곽빈 91
        };
        s.clear = Prize(0, 3000, "tier_rare", 5);
        s.again = Prize(2000, 0, "tier_special", 1);
        v.push_back(s);
        return v;
    }();
    return list;
}

const ShowdownDef* FindShowdown(std::string_view id)
{
    for (const ShowdownDef& d : Showdowns()) {
        if (d.id == id) {
            return &d;
        }
    }
    return nullptr;
}

bool ShowdownOppCard(const Card& card)
{
    return card.series == "live27" && card.tier >= Tier::Epic;
}

Opponent ShowdownOpponent(const Catalog& catalog, const ShowdownDef& def, int stage)
{
    std::vector<const Card*> bats;
    std::vector<const Card*> arms;
    for (const Card& c : catalog.Cards()) {
        if (ShowdownOppCard(c)) {
            (c.pitcher ? arms : bats).push_back(&c);
        }
    }
    auto Better = [](const Card* a, const Card* b) { return a->ovr != b->ovr ? a->ovr > b->ovr : a->id < b->id; };
    std::sort(bats.begin(), bats.end(), Better);
    std::sort(arms.begin(), arms.end(), Better);
    Opponent o;
    std::set<std::string> used;
    std::size_t slot = 0;
    auto Put = [&](const Card* c, const char* pos) {
        o.lineup.order[slot] = c->id;
        o.lineup.spot[slot] = pos;
        used.insert(c->id);
        ++slot;
    };
    // 주 포지션이 맞는 사람부터, 없으면 그 자리를 볼 수 있는 사람
    for (const char* pos : kFieldSpots) {
        if (std::string_view(pos) == "DH") {
            continue;
        }
        const Card* pick = nullptr;
        for (int pass = 0; pass < 2 && pick == nullptr; ++pass) {
            for (const Card* c : bats) {
                if (!used.contains(c->id) && (pass == 0 ? c->primaryPosition == pos : c->CanPlay(pos))) {
                    pick = c;
                    break;
                }
            }
        }
        if (pick == nullptr) {
            o.full = false;
            continue;
        }
        Put(pick, pos);
    }
    for (const Card* c : bats) {
        if (!used.contains(c->id) && slot < 9) {
            Put(c, "DH");
            break;
        }
    }
    o.full &= slot == 9;
    // 투수: 그 관문 보스가 선발, 나머지 선발진은 SP, 불펜은 RP·CP 부터 (저마다 OVR 순)
    const std::size_t st = static_cast<std::size_t>(std::clamp(stage, 0, static_cast<int>(def.stages.size()) - 1));
    std::vector<const Card*> staff;
    for (const Card* c : arms) {
        if (c->id == def.stages[st].boss) {
            staff.insert(staff.begin(), c);
        } else {
            staff.push_back(c);
        }
    }
    if (!staff.empty()) {
        std::stable_partition(staff.begin() + 1, staff.end(), [](const Card* c) { return c->Starts(); });
        const auto extra = std::find_if(staff.begin() + 1, staff.end(), [](const Card* c) { return !c->Starts(); });
        if (extra - staff.begin() > 5) { // 선발진에 못 든 SP 는 불펜 투수 뒤로
            std::rotate(staff.begin() + 5, extra, staff.end());
        }
    }
    for (std::size_t i = 0; i < staff.size(); ++i) {
        if (i < o.lineup.rotation.size()) {
            o.lineup.rotation[i] = staff[i]->id;
        } else if (i - o.lineup.rotation.size() < o.lineup.bullpen.size()) {
            o.lineup.bullpen[i - o.lineup.rotation.size()] = staff[i]->id;
        }
    }
    o.full &= !staff.empty() && staff.front()->id == def.stages[st].boss;
    o.score = TeamScore(catalog, o.lineup);
    return o;
}

void StartShowdown(const Catalog& catalog, Club& club, const ShowdownDef& def)
{
    ShowdownRun run;
    run.active = true;
    run.id = def.id;
    run.seed = random::DeriveSeed(club.seed, "showdown:" + def.id + ":" + std::to_string(club.showdowns));
    ++club.showdowns;
    run.picks = def.firstPicks;
    random::Rng rng(random::DeriveSeed(run.seed, "fill"));
    const std::set<std::string> opp = OppPeople(catalog, def);
    std::set<std::string> people;
    for (std::size_t k = 0; k < kFieldSpots.size(); ++k) {
        const std::string_view pos = kFieldSpots[k];
        // 베이스 등급에서 주 포지션이 맞는 사람, 없으면 노말 · 그 자리를 볼 수 있는 사람 순
        for (int pass = 0; pass < 4 && run.spot[k].empty(); ++pass) {
            std::vector<const Card*> pool;
            for (const Card& c : catalog.Cards()) {
                const bool tierOk = pass % 2 == 0 ? c.tier == Tier::Base : c.tier <= Tier::Normal;
                const bool posOk = pos == "DH" || pass < 2 ? (pos == "DH" ? !c.pitcher : c.primaryPosition == pos) : c.CanPlay(pos);
                if (LiveHitter(c) && tierOk && posOk && !opp.contains(Person(c.id)) && !people.contains(Person(c.id))) {
                    pool.push_back(&c);
                }
            }
            if (!pool.empty()) {
                const Card* c = pool[rng.NextBelow(static_cast<std::uint32_t>(pool.size()))];
                run.spot[k] = c->id;
                people.insert(Person(c->id));
            }
        }
    }
    club.showdown = run;
    club.progress[Key(def) + ":runs"] += 1;
}

void QuitShowdown(Club& club)
{
    club.showdown = ShowdownRun{};
}

std::vector<ShowdownChoice> ShowdownChoices(const Catalog& catalog, const Club& club)
{
    std::vector<ShowdownChoice> out;
    const ShowdownRun& run = club.showdown;
    const ShowdownDef* def = FindShowdown(run.id);
    if (!run.active || def == nullptr || run.picks <= 0) {
        return out;
    }
    random::Rng rng(random::DeriveSeed(run.seed, 1000 + static_cast<std::uint64_t>(run.draws)));
    std::vector<int> open;
    for (int k = 0; k < static_cast<int>(run.spot.size()); ++k) {
        if (!run.drafted[static_cast<std::size_t>(k)]) {
            open.push_back(k);
        }
    }
    if (open.empty()) { // 다 뽑았으면 아무 자리나 바꾼다
        for (int k = 0; k < static_cast<int>(run.spot.size()); ++k) {
            open.push_back(k);
        }
    }
    for (std::size_t i = open.size(); i > 1; --i) {
        std::swap(open[i - 1], open[rng.NextBelow(static_cast<std::uint32_t>(i))]);
    }
    const std::set<std::string> opp = OppPeople(catalog, *def);
    std::set<std::string> people;
    for (const std::string& id : run.spot) {
        if (!id.empty()) {
            people.insert(Person(id));
        }
    }
    for (int i = 0; i < 5; ++i) {
        const int spot = open[static_cast<std::size_t>(i) % open.size()];
        const std::string_view pos = kFieldSpots[static_cast<std::size_t>(spot)];
        std::size_t t = rng.Categorical(kDraftWeights);
        const Card* pick = nullptr;
        for (int tries = 0; tries < 4 && pick == nullptr; ++tries) { // 그 등급에 사람이 없으면 한 등급씩 내린다
            std::vector<const Card*> pool;
            for (const Card& c : catalog.Cards()) {
                if (LiveHitter(c) && c.tier == kDraftTiers[t] && c.CanPlay(pos) && !opp.contains(Person(c.id)) &&
                    !people.contains(Person(c.id))) {
                    pool.push_back(&c);
                }
            }
            if (!pool.empty()) {
                pick = pool[rng.NextBelow(static_cast<std::uint32_t>(pool.size()))];
            } else {
                t = t == 0 ? std::size(kDraftTiers) - 1 : t - 1;
            }
        }
        if (pick != nullptr) {
            people.insert(Person(pick->id));
            out.push_back({pick, spot});
        }
    }
    return out;
}

bool ShowdownDraft(const Catalog& catalog, Club& club, int choice)
{
    const std::vector<ShowdownChoice> list = ShowdownChoices(catalog, club);
    if (choice < 0 || choice >= static_cast<int>(list.size())) {
        return false;
    }
    ShowdownRun& run = club.showdown;
    const ShowdownChoice& c = list[static_cast<std::size_t>(choice)];
    run.spot[static_cast<std::size_t>(c.spot)] = c.card->id;
    run.drafted[static_cast<std::size_t>(c.spot)] = true;
    --run.picks;
    ++run.draws;
    return true;
}

Lineup ShowdownLineup(const Catalog& catalog, const Club& club)
{
    const ShowdownRun& run = club.showdown;
    std::vector<std::size_t> idx;
    for (std::size_t k = 0; k < run.spot.size(); ++k) {
        idx.push_back(k);
    }
    auto Ovr = [&catalog, &run](std::size_t k) {
        const Card* c = catalog.Find(run.spot[k]);
        return c != nullptr ? c->ovr : 0;
    };
    std::stable_sort(idx.begin(), idx.end(), [&Ovr](std::size_t a, std::size_t b) { return Ovr(a) > Ovr(b); });
    Lineup l;
    for (std::size_t i = 0; i < idx.size(); ++i) {
        l.order[i] = run.spot[idx[i]];
        l.spot[i] = kFieldSpots[idx[i]];
    }
    // 치지 않으니 던지지도 않지만 엔진에 선발이 있어야 한다: 내 편성의 투수 (타선과 같은 사람은 뺀다)
    std::set<std::string> people;
    for (const std::string& id : run.spot) {
        people.insert(Person(id));
    }
    auto Keep = [&people](const std::string& id) { return id.empty() || people.contains(Person(id)) ? std::string() : id; };
    for (std::size_t i = 0; i < l.rotation.size(); ++i) {
        l.rotation[i] = Keep(club.lineup.rotation[i]);
    }
    for (std::size_t i = 0; i < l.bullpen.size(); ++i) {
        l.bullpen[i] = Keep(club.lineup.bullpen[i]);
    }
    return l;
}

double ShowdownScore(const Catalog& catalog, const Club& club)
{
    double sum = 0.0;
    for (const std::string& id : club.showdown.spot) {
        const Card* c = catalog.Find(id);
        sum += c != nullptr ? c->ovr : 0;
    }
    return sum / 9.0;
}

std::vector<ShowdownOffer> ShowdownOffers(const Club& club)
{
    std::vector<ShowdownOffer> out;
    const ShowdownRun& run = club.showdown;
    if (!run.active || !run.choosing) {
        return out;
    }
    ShowdownOffer draft;
    draft.kind = ShowdownPrize::Draft;
    draft.nameKo = "드래프트 1번";
    out.push_back(draft);
    // 혜택: 아직 없는 것 가운데 하나
    std::vector<const PerkDef*> left;
    for (const PerkDef& p : Perks()) {
        const bool had = std::any_of(run.perks.begin(), run.perks.end(), [&p](const auto& h) { return h.first == p.add.front().first; });
        if (!had) {
            left.push_back(&p);
        }
    }
    if (!left.empty()) {
        random::Rng rng(random::DeriveSeed(run.seed, 2000 + static_cast<std::uint64_t>(run.stage)));
        const PerkDef* p = left[rng.NextBelow(static_cast<std::uint32_t>(left.size()))];
        ShowdownOffer perk;
        perk.kind = ShowdownPrize::Perk;
        perk.nameKo = p->nameKo;
        perk.perk = p->add;
        out.push_back(perk);
    }
    ShowdownOffer bonus;
    bonus.kind = ShowdownPrize::Bonus;
    bonus.bonus = run.stage < 2 ? 1 : 2;
    bonus.nameKo = "보너스 +" + std::to_string(bonus.bonus) + "점";
    out.push_back(bonus);
    return out;
}

void ShowdownTake(Club& club, int choice)
{
    const std::vector<ShowdownOffer> list = ShowdownOffers(club);
    if (choice < 0 || choice >= static_cast<int>(list.size())) {
        return;
    }
    ShowdownRun& run = club.showdown;
    const ShowdownOffer& o = list[static_cast<std::size_t>(choice)];
    if (o.kind == ShowdownPrize::Draft) {
        ++run.picks;
    } else if (o.kind == ShowdownPrize::Perk) {
        run.perks.insert(run.perks.end(), o.perk.begin(), o.perk.end());
    } else {
        run.bonus += o.bonus;
    }
    run.choosing = false;
    ++run.stage;
}

int ShowdownNeed(const Club& club, const ShowdownDef& def)
{
    const ShowdownRun& run = club.showdown;
    const ShowdownStage& st = def.stages[static_cast<std::size_t>(std::clamp(run.stage, 0, static_cast<int>(def.stages.size()) - 1))];
    return st.final ? std::max(1, st.runs - run.bonus) : st.runs;
}

ShowdownOutcome FinishShowdownGame(Club& club, const ShowdownDef& def, int runs, bool autoResult, bool direct)
{
    ShowdownOutcome out;
    ShowdownRun& run = club.showdown;
    out.stage = std::clamp(run.stage, 0, static_cast<int>(def.stages.size()) - 1);
    const ShowdownStage& st = def.stages[static_cast<std::size_t>(out.stage)];
    out.final = st.final;
    out.won = runs >= ShowdownNeed(club, def);
    out.game = FinishGame(club, GameKind::Showdown, "", out.stage, out.won, autoResult, direct);
    if (out.won) {
        run.won |= 1 << out.stage;
        club.progress[Key(def) + ":best"] = std::max(club.progress[Key(def) + ":best"], out.stage + 1);
    }
    if (!st.final) {
        if (out.won) {
            run.choosing = true; // 보상을 고르면 다음 관문
        } else {
            ++run.stage;
        }
        return out;
    }
    out.runOver = true;
    if (out.won) {
        const int clears = ++club.progress[Key(def) + ":clear"];
        out.firstClear = clears == 1;
        out.clear = out.firstClear ? def.clear : def.again;
        club.coins += out.clear.coins;
        club.xp += out.clear.xp;
        if (!out.clear.pack.empty()) {
            club.packs[out.clear.pack] += out.clear.packCount;
        }
        if (out.firstClear) {
            GrantCard(club, st.boss);
            out.clearCard = st.boss;
        }
    }
    QuitShowdown(club);
    return out;
}

int ShowdownClears(const Club& club, const ShowdownDef& def)
{
    const auto it = club.progress.find(Key(def) + ":clear");
    return it == club.progress.end() ? 0 : it->second;
}

} // namespace kbu::cards

#include "kbu/cards/club_game.hpp"

#include "kbu/domain/attributes.hpp"
#include "kbu/random/rng.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace kbu::cards {
namespace {

std::vector<std::string> AllCards(const Lineup& l)
{
    std::vector<std::string> out;
    out.insert(out.end(), l.order.begin(), l.order.end());
    out.insert(out.end(), l.bench.begin(), l.bench.end());
    out.insert(out.end(), l.rotation.begin(), l.rotation.end());
    out.insert(out.end(), l.bullpen.begin(), l.bullpen.end());
    return out;
}

} // namespace

Result<domain::Player> CardToPlayer(const data::LoadedPack& pack, const Card& card)
{
    using domain::Position;
    domain::Player p;
    p.id = PlayerId(static_cast<std::uint32_t>(pack.players.size()));
    p.sourceId = card.id;
    p.nameKo = card.nameKo;
    if (card.birthDate.size() == 10) {
        p.birthYear = std::atoi(card.birthDate.substr(0, 4).c_str());
        p.birthMonth = std::max(1, std::atoi(card.birthDate.substr(5, 2).c_str()));
        p.birthDay = std::max(1, std::atoi(card.birthDate.substr(8, 2).c_str()));
    }
    p.throws = card.throws == "L" ? domain::Hand::Left : domain::Hand::Right;
    p.bats = card.bats == "L" ? domain::BatSide::Left : card.bats == "S" ? domain::BatSide::Switch : domain::BatSide::Right;
    p.role = card.pitcher ? domain::RegisteredRole::Pitcher : domain::RegisteredRole::Fielder;
    const auto primary = domain::ParsePosition(card.primaryPosition);
    if (!primary) {
        return MakeError(ErrorCode::ValidationError, "카드 주 포지션을 모름: " + card.id);
    }
    p.primaryPosition = *primary;
    for (const auto& [key, skill] : card.positions) {
        if (const auto pos = domain::ParsePosition(key)) {
            p.positionSkill[domain::PositionIndex(*pos)] = static_cast<std::uint8_t>(std::clamp(skill, 1, 100));
        }
    }
    if (p.PositionSkill(p.primaryPosition) == 0) {
        p.positionSkill[domain::PositionIndex(p.primaryPosition)] = 50;
    }
    p.bat.fill(20);
    for (const auto& [key, v] : card.batting) {
        if (const auto a = domain::ParseBatAttr(key)) {
            p.bat[static_cast<std::size_t>(*a)] = static_cast<std::uint8_t>(std::clamp(v, domain::kAttrMin, domain::kAttrMax));
        }
    }
    p.pit.fill(1);
    for (const auto& [key, v] : card.pitching) {
        if (const auto a = domain::ParsePitAttr(key)) {
            p.pit[static_cast<std::size_t>(*a)] = static_cast<std::uint8_t>(std::clamp(v, domain::kAttrMin, domain::kAttrMax));
        }
    }
    p.hidden.fill(static_cast<std::uint8_t>(domain::kAttrAverage));
    if (card.pitcher) {
        p.fastballKmh = card.fastballKmh > 100.0 ? card.fastballKmh : 140.0;
        for (const auto& [type, prof] : card.arsenal) {
            if (const auto t = pack.FindPitchType(type)) {
                p.arsenal.push_back(domain::PitchSkill{*t, std::clamp(prof, 1, 100)});
            }
        }
        if (p.arsenal.empty()) {
            const auto ff = pack.FindPitchType("FF");
            if (!ff) {
                return MakeError(ErrorCode::ValidationError, "팩에 직구 구종이 없음");
            }
            p.arsenal.push_back(domain::PitchSkill{*ff, 50});
        }
    }
    return p;
}

Result<ClubGame> MakeClubGame(const data::LoadedPack& base, const Catalog& catalog, const CardSide& away, const CardSide& home,
                              std::string_view stadium, std::uint64_t seed)
{
    ClubGame out;
    out.pack = base;
    data::LoadedPack& pack = out.pack;
    const auto homeTeam = pack.FindTeam(home.teamId);
    auto awayTeam = pack.FindTeam(away.teamId);
    if (!homeTeam || !awayTeam) {
        return MakeError(ErrorCode::ValidationError, "경기 구단을 모름: " + home.teamId + " / " + away.teamId);
    }
    if (*awayTeam == *homeTeam) {
        // 같은 구단끼리면 원정은 다음 1군 구단 칸을 빌리고, 그 칸의 이름·로고 id 를 원래 구단 것으로 바꾼다
        for (const auto& t : pack.teams) {
            if (t.level == domain::TeamLevel::First && t.id != *homeTeam) {
                awayTeam = t.id;
                break;
            }
        }
        const domain::Team& real = pack.teams[homeTeam->value];
        domain::Team& lent = pack.teams[awayTeam->value];
        lent.sourceId = real.sourceId;
        lent.nameKo = real.nameKo;
        lent.shortName = real.shortName;
    }
    if (!home.nameKo.empty()) {
        pack.teams[homeTeam->value].nameKo = home.nameKo;
        pack.teams[homeTeam->value].shortName = home.shortName.empty() ? home.nameKo : home.shortName;
    }
    if (!away.nameKo.empty()) {
        pack.teams[awayTeam->value].nameKo = away.nameKo;
        pack.teams[awayTeam->value].shortName = away.shortName.empty() ? away.nameKo : away.shortName;
    }
    if (!stadium.empty()) {
        const auto it = pack.stadiumIndex.find(std::string(stadium));
        if (it != pack.stadiumIndex.end()) {
            pack.teams[homeTeam->value].homeStadium = StadiumId(it->second);
        }
    }
    auto Side = [&](const CardSide& side, TeamId team, match::TeamSetup& ts) -> Status {
        ts.team = team;
        ts.roster.clear();
        std::map<std::string, PlayerId, std::less<>> made;
        for (const std::string& id : AllCards(side.lineup)) {
            if (id.empty()) {
                continue;
            }
            const Card* c = catalog.Find(id);
            if (c == nullptr) {
                return MakeError(ErrorCode::ValidationError, "편성에 없는 카드: " + id);
            }
            if (made.contains(id)) {
                return MakeError(ErrorCode::ValidationError, "편성에 같은 카드가 두 번: " + id);
            }
            Card boosted;
            if (!side.boost.empty() && !c->pitcher) {
                boosted = *c;
                for (auto& [key, v] : boosted.batting) {
                    for (const auto& [prefix, add] : side.boost) {
                        if (key.rfind(prefix, 0) == 0) {
                            v += add;
                        }
                    }
                }
                c = &boosted;
            }
            auto pl = CardToPlayer(pack, *c);
            if (!pl) {
                return pl.GetError();
            }
            made.emplace(id, pl.Value().id);
            ts.roster.push_back(pl.Value().id);
            pack.players.push_back(std::move(pl).Value());
            pack.careers.resize(pack.players.size()); // 유니폼·전광판·중계 화면이 여기서 등번호를 읽는다
            pack.careers.back().uniformNumber = c->uniform;
        }
        pack.teams[team.value].roster = ts.roster;
        ts.userLineup = true;
        for (std::size_t k = 0; k < 9; ++k) {
            ts.userOrder[k] = made[side.lineup.order[k]];
            const auto pos = domain::ParsePosition(side.lineup.spot[k]);
            ts.userPositions[k] = pos ? *pos : domain::Position::DesignatedHitter;
        }
        const std::string& sp = side.lineup.rotation[static_cast<std::size_t>(std::clamp(side.rotationSlot, 0, 4))];
        ts.userStarter = made[sp];
        for (const std::string& id : side.resting) {
            if (const auto it = made.find(id); it != made.end() && id != sp) {
                ts.unavailable.push_back(it->second);
            }
        }
        ts.rotationSlot = side.rotationSlot;
        return Status::Success();
    };
    if (auto s = Side(away, *awayTeam, out.setup.away); !s) {
        return s.GetError();
    }
    if (auto s = Side(home, *homeTeam, out.setup.home); !s) {
        return s.GetError();
    }
    out.setup.seed = seed;
    out.setup.month = 5;
    return out;
}

Opponent MakeOpponent(const Catalog& catalog, std::string_view orgTeamId, double target, std::uint64_t seed)
{
    return MakeOpponentIf(catalog, orgTeamId, target, seed, [](const Card&) { return true; });
}

Opponent MakeOpponentIf(const Catalog& catalog, std::string_view orgTeamId, double target, std::uint64_t seed,
                        const std::function<bool(const Card&)>& allow)
{
    // 보상으로만 받는 전체 컬렉션 카드(99)는 상대로도 쓰지 않는다
    std::vector<const Card*> bats;
    std::vector<const Card*> arms;
    for (const Card& c : catalog.Cards()) {
        if (c.series == "collection" || !allow(c)) {
            continue;
        }
        (c.pitcher ? arms : bats).push_back(&c);
    }
    Opponent best;
    double want = target;
    for (int round = 0; round < 10; ++round) {
        random::Rng rng(random::DeriveSeed(seed, static_cast<std::uint64_t>(round)));
        std::set<std::string> used;
        std::set<std::string> people; // 같은 선수의 다른 카드는 한 번만 (편성 검사와 같은 기준)
        auto Pick = [&](const std::vector<const Card*>& from, auto&& ok, double aim) -> const Card* {
            const Card* pick = nullptr;
            double bestCost = 1e9;
            for (const Card* c : from) {
                if (used.contains(c->id) || people.contains(c->id.substr(c->id.rfind(':') + 1)) || !ok(*c)) {
                    continue;
                }
                double cost = std::abs(c->ovr - aim) + (c->orgTeamId == orgTeamId ? 0.0 : 3.0);
                cost += static_cast<double>(rng.NextBelow(300)) / 100.0; // 0~3 흔들기
                if (cost < bestCost) {
                    bestCost = cost;
                    pick = c;
                }
            }
            if (pick != nullptr) {
                used.insert(pick->id);
                people.insert(pick->id.substr(pick->id.rfind(':') + 1));
            }
            return pick;
        };
        Club temp;
        bool full = true;
        for (const char* spot : kFieldSpots) {
            const std::string s = spot;
            full &= Pick(bats, [&s](const Card& c) { return c.CanPlay(s); }, want) != nullptr;
        }
        for (int i = 0; i < 5; ++i) {
            full &= Pick(bats, [](const Card&) { return true; }, want - 6.0) != nullptr;
        }
        for (int i = 0; i < 5; ++i) {
            const Card* sp = Pick(arms, [](const Card& c) { return c.Starts(); }, want);
            full &= (sp != nullptr ? sp : Pick(arms, [](const Card& c) { return c.stamina >= kStarterStamina; }, want)) != nullptr;
        }
        for (int i = 0; i < 8; ++i) {
            full &= Pick(arms, [](const Card& c) { return c.Relieves(); }, i < 4 ? want : want - 6.0) != nullptr;
        }
        if (!full) {
            if (round == 0) {
                best.full = false; // 조건으로는 27장을 못 채운다
            }
            break;
        }
        for (const std::string& id : used) {
            temp.owned[id] = 1;
        }
        Lineup l = AutoLineup(catalog, temp);
        const double score = TeamScore(catalog, l);
        if (round == 0 || std::abs(score - target) < std::abs(best.score - target)) {
            best.lineup = l;
            best.score = score;
            best.full = true;
        }
        if (std::abs(score - target) <= 1.0) {
            break;
        }
        want += target - score;
    }
    return best;
}

double ChallengeTarget(int stage)
{
    const int s = std::clamp(stage, 1, kChallengeStages);
    return 55.0 + (s - 1) * (30.0 / (kChallengeStages - 1));
}

GameReward RewardFor(GameKind kind, bool won, bool autoResult, bool firstClear, int stage)
{
    GameReward r;
    if (kind == GameKind::Quick) {
        r.coins = won ? 150 : 50;
        r.xp = won ? 300 : 120; // 2026-12-24 보상 속도 시험: 경기 XP ×3 (XP 길 50만이 약 100시간)
    }
    else if (kind == GameKind::Event) {
        const int w = std::clamp(stage, 0, 12);
        r.coins = won ? 150 + 25 * w : 50;
        r.xp = won ? 300 + 30 * w : 120;
    }
    else if (kind == GameKind::Showdown) {
        const int st = std::clamp(stage, 0, 9);
        r.coins = won ? 200 + 50 * st : 50;
        r.xp = won ? 150 + 25 * st : 40;
    }
    else if (kind == GameKind::League) {
        r.coins = won ? 450 : 75; // 도전 길 5단계와 같은 값
        r.xp = won ? 600 : 240;
    }
    else {
        r.coins = won ? 300 + 30 * std::clamp(stage, 1, kChallengeStages) : 75;
        r.xp = won ? 600 : 240;
        if (won && firstClear) {
            r.firstClear = true;
            if (stage >= kChallengeStages) {
                r.pack = "tier_rare";
                r.packCount = 1;
            }
            else if (stage == 5) {
                r.pack = "tier_special";
                r.packCount = 1;
            }
            else {
                r.pack = "normal";
                r.packCount = 1;
            }
        }
    }
    if (autoResult) {
        r.coins /= 2; // 자동 결과는 코인 50% (docs/31 §8)
    }
    return r;
}

const char* DifficultyName(int difficulty)
{
    static const char* const kNames[kDifficulties] = {"루키", "베테랑", "올스타", "명예의 전당", "레전드"};
    return kNames[std::clamp(difficulty, 0, kDifficulties - 1)];
}

double DifficultyEase(int difficulty)
{
    static constexpr double kEase[kDifficulties] = {0.5, 0.75, 1.0, 1.25, 1.5};
    return kEase[std::clamp(difficulty, 0, kDifficulties - 1)];
}

double DifficultyXpMult(int difficulty)
{
    static constexpr double kMult[kDifficulties] = {1.0, 1.0, 1.1, 1.25, 1.5}; // 초기안: 보상 속도 시험으로 맞춘다
    return kMult[std::clamp(difficulty, 0, kDifficulties - 1)];
}

GameReward FinishGame(Club& club, GameKind kind, std::string_view orgTeamId, int stage, bool won, bool autoResult, bool direct)
{
    const auto it = club.cleared.find(orgTeamId);
    const int before = it == club.cleared.end() ? 0 : it->second;
    const bool first = kind == GameKind::Challenge && won && stage > before;
    GameReward r = RewardFor(kind, won, autoResult, first, stage);
    if (direct && !autoResult) {
        const auto boosted = static_cast<std::int64_t>(std::llround(static_cast<double>(r.xp) * DifficultyXpMult(club.difficulty)));
        r.difficultyXp = boosted - r.xp;
        r.xp = boosted;
    }
    club.coins += r.coins;
    club.xp += r.xp;
    if (!r.pack.empty()) {
        club.packs[r.pack] += r.packCount;
    }
    if (first) {
        club.cleared[std::string(orgTeamId)] = stage;
    }
    ++club.games;
    club.wins += won ? 1 : 0;
    club.rotationSlot = (club.rotationSlot + 1) % 5;
    return r;
}

int NextStage(const Club& club, std::string_view orgTeamId)
{
    const auto it = club.cleared.find(orgTeamId);
    return std::min(kChallengeStages, (it == club.cleared.end() ? 0 : it->second) + 1);
}

} // namespace kbu::cards

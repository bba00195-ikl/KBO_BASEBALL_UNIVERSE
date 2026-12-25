#include "kbu/cards/club_reward.hpp"

#include "kbu/cards/club_market.hpp"

#include <yyjson.h>

#include <algorithm>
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
using DocPtr = std::unique_ptr<yyjson_doc, DocDeleter>;

Result<DocPtr> ReadJson(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::IoError, "파일을 열 수 없음: " + path.string());
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    yyjson_read_err err{};
    yyjson_doc* doc = yyjson_read_opts(const_cast<char*>(text.data()), text.size(), YYJSON_READ_NOFLAG, nullptr, &err);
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

int Get(const Club& club, const std::string& key)
{
    const auto it = club.progress.find(key);
    return it == club.progress.end() ? 0 : it->second;
}

bool Owns(const Club& club, std::string_view id)
{
    const auto it = club.owned.find(id);
    return it != club.owned.end() && it->second > 0;
}

// XP 길은 칸이 늘거나 줄어도 받은 칸이 밀리지 않게 XP 로 적는다 (got:xp1:x15000), 프로그램은 칸 순서로
std::string StepKey(const Track& track, int step)
{
    if (track.kind == "xp") {
        return "got:" + track.id + ":x" + std::to_string(track.steps[static_cast<std::size_t>(step)].need);
    }
    return "got:" + track.id + ":" + std::to_string(step);
}
// 카드 보상은 카드 칸끼리 센 순서로, 코인 보상은 장수로 적는다 (코인 칸이 생기기 전 저장의 "받음"이 그대로 맞게)
std::string TierKey(const Collection& c, int tier)
{
    const CollectionTier& t = c.tiers[static_cast<std::size_t>(tier)];
    if (t.card.empty()) {
        return "got:col:" + c.id + ":coin" + std::to_string(t.need);
    }
    const auto cards = std::count_if(c.tiers.begin(), c.tiers.begin() + tier, [](const CollectionTier& x) { return !x.card.empty(); });
    return "got:col:" + c.id + ":" + std::to_string(cards);
}
std::string MissionKey(const Track& track, const Mission& m) { return "m:" + track.id + ":" + m.id; }

// 시리즈 프로그램 95점 팩. 원년 1982 는 상점 판매 카드가 없어 디럭스 팩 대신 원년 Chase 팩 (초기안, 사용자 확인 필요)
std::string SeriesPack(const std::string& series)
{
    if (series == "newuniform27") {
        return "deluxe_newuniform27";
    }
    return "chase1";
}

// 구단 10개 (도전 길과 같은 순서)
constexpr const char* kOrgs[] = {"kbo:team_kia", "kbo:team_lg", "kbo:team_hanwha", "kbo:team_kiwoom", "kbo:team_nc",
                                 "kbo:team_samsung", "kbo:team_lotte", "kbo:team_doosan", "kbo:team_ssg", "kbo:team_kt"};
constexpr const char* kOrgKo[] = {"KIA", "LG", "한화", "키움", "NC", "삼성", "롯데", "두산", "SSG", "KT"};
constexpr const char* kDream[] = {"kbo:team_doosan", "kbo:team_lotte", "kbo:team_samsung", "kbo:team_ssg", "kbo:team_kt"};
constexpr const char* kNanum[] = {"kbo:team_lg", "kbo:team_kia", "kbo:team_nc", "kbo:team_hanwha", "kbo:team_kiwoom"};

// 시리즈 프로그램 미션 (초기안, docs/34 §4.7 "구현 때 안을 따로 보여 드린다"): 모두 채우면 정확히 100점
std::vector<Mission> SeriesMissions(const std::string& nameKo)
{
    return {
        {"win", "아무 경기 이기기", MissionKind::AnyWin, 0, 4, 5},
        {"lineup1", nameKo + " 카드 1장 이상 선발로 이기기", MissionKind::LineupWin, 1, 5, 6},
        {"lineup3", nameKo + " 카드 3장 이상 선발로 이기기", MissionKind::LineupWin, 3, 10, 2},
        {"own4", nameKo + " 카드 4장 모으기", MissionKind::Own, 4, 15, 1},
        {"own8", nameKo + " 카드 8장 모으기", MissionKind::Own, 8, 15, 1},
    };
}

// 이 경기 선발 (타순 9명 + 이 경기 선발 투수). FinishGame 이 순번을 이미 넘겼으므로 한 칸 앞
std::vector<const Card*> Starters(const Catalog& catalog, const Club& club)
{
    std::vector<const Card*> out;
    for (const std::string& id : club.lineup.order) {
        if (const Card* c = catalog.Find(id)) {
            out.push_back(c);
        }
    }
    const int slot = (club.rotationSlot + 4) % 5;
    if (const Card* c = catalog.Find(club.lineup.rotation[static_cast<std::size_t>(slot)])) {
        out.push_back(c);
    }
    return out;
}

Prize CardPrize(yyjson_val* card) { return Prize{Str(card, "cardId"), {}, 0, 0}; }

} // namespace

const Track* Season::FindTrack(std::string_view id) const
{
    for (const Track& t : tracks) {
        if (t.id == id) {
            return &t;
        }
    }
    return nullptr;
}

const Collection* Season::FindCollection(std::string_view id) const
{
    for (const Collection& c : collections) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

Result<Season> LoadSeason(const std::filesystem::path& packDir, const Catalog& catalog)
{
    auto doc = ReadJson(packDir / "cards" / "season1.json");
    if (!doc) {
        return doc.GetError();
    }
    yyjson_val* root = yyjson_doc_get_root(doc.Value().get());
    Season season;

    // 1회 XP 보상 길
    {
        yyjson_val* xp = yyjson_obj_get(root, "xpPath1");
        Track t;
        t.id = "xp1";
        t.nameKo = "1회 XP 보상 길";
        t.kind = "xp";
        t.maxPoints = Int(xp, "maxXp");
        std::size_t i = 0;
        std::size_t n = 0;
        yyjson_val* r = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(xp, "rewards"), i, n, r)
        {
            RewardStep s;
            s.need = Int(r, "xp");
            if (yyjson_val* card = yyjson_obj_get(r, "card"); yyjson_is_obj(card)) {
                s.prize = CardPrize(card);
            }
            else if (yyjson_val* pr = yyjson_obj_get(r, "reward"); yyjson_is_obj(pr)) {
                if (Str(pr, "type") == "coins") {
                    s.prize.coins = Int(pr, "amount");
                }
                else {
                    s.prize.pack = Str(pr, "pack");
                    s.prize.packCount = std::max(1, Int(pr, "count"));
                }
            }
            std::size_t j = 0;
            std::size_t m = 0;
            yyjson_val* ch = nullptr;
            yyjson_arr_foreach(yyjson_obj_get(r, "choice"), j, m, ch)
            {
                s.choice.push_back(Str(ch, "cardId"));
            }
            t.steps.push_back(std::move(s));
        }
        season.tracks.push_back(std::move(t));
    }

    // 시리즈 프로그램
    {
        std::size_t i = 0;
        std::size_t n = 0;
        yyjson_val* p = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(root, "programs"), i, n, p)
        {
            Track t;
            t.series = Str(p, "series");
            t.id = "prog:" + t.series;
            const std::string ko = t.series == "original82" ? "원년 1982" : t.series == "newuniform27" ? "새 유니폼" : t.series;
            t.nameKo = ko + " 프로그램";
            t.kind = "series";
            t.maxPoints = Int(p, "maxPoints");
            std::size_t j = 0;
            std::size_t m = 0;
            yyjson_val* s = nullptr;
            yyjson_arr_foreach(yyjson_obj_get(p, "steps"), j, m, s)
            {
                RewardStep step;
                step.need = Int(s, "points");
                if (yyjson_val* card = yyjson_obj_get(s, "card"); yyjson_is_obj(card)) {
                    step.prize = CardPrize(card);
                }
                else {
                    step.prize.pack = SeriesPack(t.series);
                    step.prize.packCount = 1;
                }
                t.steps.push_back(std::move(step));
            }
            t.missions = SeriesMissions(ko);
            season.tracks.push_back(std::move(t));
        }
    }

    // 구단 프로그램 10개 (초기안, docs/31 §7.1): 그 구단 카드를 선발에 넣고 친 경기로 점수, 60점 타자 주장 · 100점 투수 주장
    for (std::size_t k = 0; k < std::size(kOrgs); ++k) {
        Track t;
        t.org = kOrgs[k];
        t.id = "team:" + t.org;
        t.nameKo = std::string(kOrgKo[k]) + " 구단 프로그램";
        t.kind = "team";
        t.maxPoints = 100;
        std::string batter;
        std::string pitcher;
        for (const Card& c : catalog.Cards()) {
            if (c.series == "captain" && c.orgTeamId == t.org) {
                (c.pitcher ? pitcher : batter) = c.id;
            }
        }
        t.steps = {
            {10, Prize{{}, {}, 0, 500}, {}},
            {25, Prize{{}, "normal", 1, 0}, {}},
            {40, Prize{{}, {}, 0, 1000}, {}},
            {60, Prize{batter, {}, 0, 0}, {}},
            {80, Prize{{}, "tier_special", 1, 0}, {}},
            {100, Prize{pitcher, {}, 0, 0}, {}},
        };
        t.missions = {{"play", std::string(kOrgKo[k]) + " 카드를 선발에 넣고 경기 (이기면 넣은 장수의 절반, 지면 5분의 1)", MissionKind::TeamGame, 1, 0, 0}};
        season.tracks.push_back(std::move(t));
    }

    // 라이브 컬렉션: 구단 10 → 드림 → 나눔 → 전체 (docs/31 §7.2)
    auto RewardCard = [&catalog](std::string_view type, std::string_view org) {
        for (const Card& c : catalog.Cards()) {
            if (c.series == "collection" && c.collectionType == type && (org.empty() || c.collectionTeam == org)) {
                return c.id;
            }
        }
        return std::string();
    };
    for (std::size_t k = 0; k < std::size(kOrgs); ++k) {
        Collection c;
        c.org = kOrgs[k];
        c.id = "live:" + c.org;
        c.nameKo = kOrgKo[k];
        c.tab = "live";
        for (const Card& card : catalog.Cards()) {
            if (card.series == "live27" && card.orgTeamId == c.org) {
                c.cards.push_back(card.id);
            }
        }
        // 더쇼처럼 10장마다 코인 (10장 100, 20장 200 …), 다 모으면 레전드 카드
        for (int need = 10; need < static_cast<int>(c.cards.size()); need += 10) {
            c.tiers.push_back({need, {}, need * 10});
        }
        c.tiers.push_back({static_cast<int>(c.cards.size()), RewardCard("team", c.org)});
        season.collections.push_back(std::move(c));
    }
    auto League = [&](const char* id, const char* nameKo, const char* type, const auto& orgs) {
        Collection c;
        c.id = id;
        c.nameKo = nameKo;
        c.tab = "live";
        for (const char* org : orgs) {
            c.parts.push_back(std::string("live:") + org);
        }
        c.tiers.push_back({static_cast<int>(c.parts.size()), RewardCard(type, {})});
        season.collections.push_back(std::move(c));
    };
    League("live:dream", "드림 리그", "dream", kDream);
    League("live:nanum", "나눔 리그", "nanum", kNanum);
    {
        Collection c;
        c.id = "live:all";
        c.nameKo = "전체";
        c.tab = "live";
        c.parts = {"live:dream", "live:nanum"};
        c.tiers.push_back({2, RewardCard("all", {})});
        season.collections.push_back(std::move(c));
    }

    // 시리즈 컬렉션 (docs/31 §17.3)
    {
        std::size_t i = 0;
        std::size_t n = 0;
        yyjson_val* p = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(root, "collections"), i, n, p)
        {
            Collection c;
            c.id = Str(p, "series");
            c.tab = c.id;
            c.nameKo = c.id == "original82" ? "원년 1982" : c.id == "newuniform27" ? "새 유니폼" : c.id;
            std::size_t j = 0;
            std::size_t m = 0;
            yyjson_val* s = nullptr;
            yyjson_arr_foreach(yyjson_obj_get(p, "cards"), j, m, s)
            {
                c.cards.emplace_back(yyjson_get_str(s));
            }
            yyjson_arr_foreach(yyjson_obj_get(p, "tiers"), j, m, s)
            {
                c.tiers.push_back({Int(s, "count"), Str(yyjson_obj_get(s, "card"), "cardId")});
            }
            season.collections.push_back(std::move(c));
        }
    }

    {
        std::size_t i = 0;
        std::size_t n = 0;
        yyjson_val* p = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(root, "exchange"), i, n, p)
        {
            const std::string id = Str(p, "cardId");
            if (catalog.Find(id) == nullptr) {
                return MakeError(ErrorCode::ValidationError, "교환 카드가 없음: " + id);
            }
            season.exchange.push_back(id);
        }
    }

    // 보상 카드가 카드 목록에 다 있는지
    for (const Track& t : season.tracks) {
        for (const RewardStep& s : t.steps) {
            if (!s.prize.card.empty() && catalog.Find(s.prize.card) == nullptr) {
                return MakeError(ErrorCode::ValidationError, "보상 카드가 없음: " + s.prize.card);
            }
            for (const std::string& id : s.choice) {
                if (catalog.Find(id) == nullptr) {
                    return MakeError(ErrorCode::ValidationError, "고르는 보상 카드가 없음: " + id);
                }
            }
        }
    }
    for (const Collection& c : season.collections) {
        for (const CollectionTier& tier : c.tiers) {
            if (tier.coins <= 0 && catalog.Find(tier.card) == nullptr) {
                return MakeError(ErrorCode::ValidationError, "컬렉션 보상 카드가 없음: " + c.id);
            }
        }
    }
    return season;
}

std::int64_t TrackPoints(const Club& club, const Track& track)
{
    if (track.kind == "xp") {
        return club.xp;
    }
    return std::min(Get(club, "pts:" + track.id), track.maxPoints);
}

int MissionDone(const Club& club, const Track& track, const Mission& mission) { return Get(club, MissionKey(track, mission)); }

bool StepClaimed(const Club& club, const Track& track, int step)
{
    return step >= 0 && step < static_cast<int>(track.steps.size()) && Get(club, StepKey(track, step)) > 0;
}

bool StepReady(const Club& club, const Track& track, int step)
{
    if (step < 0 || step >= static_cast<int>(track.steps.size()) || StepClaimed(club, track, step)) {
        return false;
    }
    return TrackPoints(club, track) >= track.steps[static_cast<std::size_t>(step)].need;
}

bool Registered(const Club& club, std::string_view cardId) { return Get(club, "reg:" + std::string(cardId)) > 0; }

std::vector<std::string> Registrable(const Club& club, const Collection& collection)
{
    std::vector<std::string> out;
    for (const std::string& id : collection.cards) {
        if (Owns(club, id) && !Registered(club, id) && !LastInLineup(club, id)) {
            out.push_back(id);
        }
    }
    return out;
}

Status RegisterCard(Club& club, const Collection& collection, std::string_view cardId)
{
    const std::string id(cardId);
    if (std::find(collection.cards.begin(), collection.cards.end(), id) == collection.cards.end()) {
        return MakeError(ErrorCode::InvalidArgument, "이 컬렉션의 카드가 아님");
    }
    if (Registered(club, id)) {
        return MakeError(ErrorCode::RuleViolation, "이미 등록한 카드입니다");
    }
    if (!Owns(club, id)) {
        return MakeError(ErrorCode::InvalidArgument, "가진 카드가 아님");
    }
    if (LastInLineup(club, id)) {
        return MakeError(ErrorCode::RuleViolation, "편성에 든 카드는 마지막 한 장을 등록할 수 없습니다");
    }
    if (--club.owned[id] <= 0) {
        club.owned.erase(id);
    }
    if (const auto held = club.progress.find("nosell:" + id); held != club.progress.end() && --held->second <= 0) {
        club.progress.erase(held);
    }
    club.progress["reg:" + id] = 1;
    return Status::Success();
}

int RegisterAll(Club& club, const Collection& collection)
{
    int n = 0;
    for (const std::string& id : Registrable(club, collection)) {
        n += RegisterCard(club, collection, id).Ok() ? 1 : 0;
    }
    return n;
}

int CollectionHave(const Club& club, const Season& season, const Collection& collection)
{
    if (!collection.parts.empty()) {
        int done = 0;
        for (const std::string& id : collection.parts) {
            const Collection* part = season.FindCollection(id);
            // 등록이 생기기 전에 완성 보상을 받은 저장은 그대로 완성으로 본다
            if (part != nullptr && (CollectionHave(club, season, *part) >= CollectionNeed(season, *part) ||
                                    (!part->tiers.empty() && TierClaimed(club, *part, static_cast<int>(part->tiers.size()) - 1)))) {
                ++done;
            }
        }
        return done;
    }
    int have = 0;
    for (const std::string& id : collection.cards) {
        have += Registered(club, id) ? 1 : 0;
    }
    return have;
}

int CollectionNeed(const Season& /*season*/, const Collection& collection)
{
    return collection.tiers.empty() ? 0 : collection.tiers.back().need;
}

bool TierClaimed(const Club& club, const Collection& collection, int tier) { return Get(club, TierKey(collection, tier)) > 0; }

bool TierReady(const Club& club, const Season& season, const Collection& collection, int tier)
{
    if (tier < 0 || tier >= static_cast<int>(collection.tiers.size()) || TierClaimed(club, collection, tier)) {
        return false;
    }
    return CollectionHave(club, season, collection) >= collection.tiers[static_cast<std::size_t>(tier)].need;
}

int ReadyCount(const Club& club, const Season& season)
{
    int n = 0;
    for (const Track& t : season.tracks) {
        for (int s = 0; s < static_cast<int>(t.steps.size()); ++s) {
            n += StepReady(club, t, s) ? 1 : 0;
        }
    }
    for (const Collection& c : season.collections) {
        for (int s = 0; s < static_cast<int>(c.tiers.size()); ++s) {
            n += TierReady(club, season, c, s) ? 1 : 0;
        }
    }
    return n;
}

Result<std::string> ClaimStep(Club& club, const Track& track, int step, std::string_view choice)
{
    if (!StepReady(club, track, step)) {
        return MakeError(ErrorCode::ValidationError, "아직 받을 수 없는 보상");
    }
    const RewardStep& s = track.steps[static_cast<std::size_t>(step)];
    std::string card = s.prize.card;
    if (!s.choice.empty()) {
        if (std::find(s.choice.begin(), s.choice.end(), choice) == s.choice.end()) {
            return MakeError(ErrorCode::ValidationError, "보스 카드는 둘 중 하나를 골라야 함");
        }
        card = std::string(choice);
    }
    if (!card.empty()) {
        GrantCard(club, card);
    }
    if (!s.prize.pack.empty()) {
        club.packs[s.prize.pack] += std::max(1, s.prize.packCount);
    }
    club.coins += s.prize.coins;
    club.progress[StepKey(track, step)] = 1;
    return card;
}

Result<std::string> ClaimTier(Club& club, const Season& season, const Collection& collection, int tier)
{
    if (!TierReady(club, season, collection, tier)) {
        return MakeError(ErrorCode::ValidationError, "아직 다 등록하지 않음");
    }
    const CollectionTier& reward = collection.tiers[static_cast<std::size_t>(tier)];
    const std::string card = reward.card;
    club.coins += reward.coins;
    if (!card.empty()) {
        GrantCard(club, card);
    }
    club.progress[TierKey(collection, tier)] = 1;
    return card;
}

namespace {

void Add(Club& club, const Track& track, const Mission& m, int times, int points, std::vector<Gain>& out)
{
    if (times <= 0 || points <= 0) {
        return;
    }
    club.progress[MissionKey(track, m)] += times;
    const std::string key = "pts:" + track.id;
    const int before = std::min(Get(club, key), track.maxPoints);
    club.progress[key] = std::min(before + points, track.maxPoints);
    const int gained = club.progress[key] - before;
    if (gained > 0) {
        club.xp += static_cast<std::int64_t>(gained) * kProgramXpPerPoint; // 프로그램 점수도 XP 길로 (2026-12-24)
        out.push_back({track.id, gained});
    }
}

} // namespace

std::vector<Gain> RecordGame(Club& club, const Catalog& catalog, const Season& season, bool won)
{
    std::vector<Gain> out;
    const std::vector<const Card*> starters = Starters(catalog, club);
    for (const Track& t : season.tracks) {
        for (const Mission& m : t.missions) {
            const int done = MissionDone(club, t, m);
            switch (m.kind) {
            case MissionKind::AnyWin:
                if (won && done < m.times) {
                    Add(club, t, m, 1, m.points, out);
                }
                break;
            case MissionKind::LineupWin: {
                const int n = static_cast<int>(std::count_if(starters.begin(), starters.end(), [&t](const Card* c) { return c->series == t.series; }));
                if (won && n >= m.count && done < m.times) {
                    Add(club, t, m, 1, m.points, out);
                }
                break;
            }
            case MissionKind::TeamGame: {
                const int n = static_cast<int>(std::count_if(starters.begin(), starters.end(), [&t](const Card* c) { return c->orgTeamId == t.org; }));
                if (n >= m.count) {
                    Add(club, t, m, 1, won ? n / 2 : n / 5, out); // 10장 넣고 이기면 5점, 지면 2점 → 약 20승에 100점 (초기안)
                }
                break;
            }
            case MissionKind::Own:
                break;
            }
        }
    }
    auto more = RefreshOwnMissions(club, catalog, season);
    out.insert(out.end(), more.begin(), more.end());
    return out;
}

std::vector<Gain> RefreshOwnMissions(Club& club, const Catalog& catalog, const Season& season)
{
    std::vector<Gain> out;
    for (const Track& t : season.tracks) {
        for (const Mission& m : t.missions) {
            if (m.kind != MissionKind::Own || MissionDone(club, t, m) >= m.times) {
                continue;
            }
            int have = 0;
            for (const Card& c : catalog.Cards()) { // 컬렉션에 등록해 사라진 카드도 모은 것으로 센다
                have += c.series == t.series && (Owns(club, c.id) || Registered(club, c.id)) ? 1 : 0;
            }
            if (have >= m.count) {
                Add(club, t, m, 1, m.points, out);
            }
        }
    }
    return out;
}

} // namespace kbu::cards

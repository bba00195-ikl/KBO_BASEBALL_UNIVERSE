#pragma once

// 다이아몬드 클럽 팩 (docs/31 §5.2, docs/34 §4.6): 팩 종류, 사기, 열기, 즉시 처분.
// 팩 결과는 구단 시드와 지금까지 연 팩 수로 정해진다. 연 순간 저장하면 다시 불러와도 바뀌지 않는다.

#include "kbu/cards/club.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kbu::cards {

// 보장 칸이 아닌 장의 기본 확률 (에픽 1%, 레어 5%, 스페셜 15%, 노말 35%, 베이스 44%; 레전더리 0%)
inline constexpr std::array<double, 6> kBaseOdds = {0.44, 0.35, 0.15, 0.05, 0.01, 0.0};

// 레전드 시리즈 39장 (docs/31 §5.2, acquire.type = "pack"): 일반 팩에서는 뜻밖에, 헤드라이너에서는 더 자주
inline constexpr double kLegendOdds = 0.002;
inline constexpr double kLegendGuardOdds = 0.05;

struct PackKind
{
    std::string id;     // normal, normal40, tier_normal, headliner01, chase1, series_newuniform27 …
    std::string nameKo; // 일반 팩
    std::string note;   // 상점에 쓰는 한 줄 설명
    int cards = 3;      // 장수
    std::optional<Tier> guarantee; // 보장 칸 1장의 최저 등급
    std::string guaranteeSeries;   // 보장 칸을 이 시리즈 판매 카드에서 뽑는다 (시리즈 팩)
    double seriesOdds = 1.0;       // 그 시리즈 카드가 나올 확률. 1 보다 작으면 나머지는 guarantee 등급 카드
    std::string featured;          // 보장 칸에서 낮은 확률로 나오는 특집 카드 id
    double featuredOdds = 0.0;
    double legendOdds = 0.0;       // 보장 칸이 아닌 장마다 레전드 시리즈 카드가 뜰 확률
    double legendGuardOdds = 0.0;  // 보장 칸에서 레전드 시리즈 카드가 뜰 확률
    std::int64_t price = 0;   // 상점 값 (0 이면 팔지 않음)
    bool inShop = false;      // 지금(출시일) 상점에 있는가
    std::string bonus;        // 사면 덤으로 주는 팩 (일반 팩 40 → chase1)
};

// 시즌 1 팩 목록. 상점 팩이 앞에 온다
const std::vector<PackKind>& PackKinds();
const PackKind* FindPack(std::string_view id);

// 장 하나의 등급별 확률 (보장 칸은 그 등급 이상만 남겨 같은 비율로 나눈다)
std::array<double, 6> SlotOdds(std::optional<Tier> atLeast);

struct PulledCard
{
    std::string id;
    Tier tier = Tier::Base;
    bool fresh = false;  // 열기 전에 없던 카드
    bool featured = false; // 특집 카드나 레전드 시리즈 카드
};

// 팩을 산다: 코인을 빼고 가진 팩에 더한다 (덤 팩 포함)
Status BuyPack(Club& club, std::string_view packId);

// 가진 팩 하나를 연다: 카드를 보관함에 넣고 연 팩 수를 늘린다. 부르는 쪽이 바로 저장한다
Result<std::vector<PulledCard>> OpenPack(const Catalog& catalog, Club& club, std::string_view packId);

// 같은 시드·같은 연 수면 같은 카드 (시험·미리보기용, 구단을 바꾸지 않는다)
Result<std::vector<PulledCard>> DrawPack(const Catalog& catalog, std::uint64_t seed, std::int64_t index, std::string_view packId);

// 즉시 처분 값 (docs/31 §5.3 초기안)
std::int64_t QuickSellValue(Tier tier);

// 카드를 n장 즉시 처분한다. 편성에 든 마지막 한 장과 보상 카드는 팔지 않는다
Status QuickSell(const Catalog& catalog, Club& club, std::string_view cardId, int count);

// 이 팩에서 나온 카드 중 두 장 이상 가진 것을 한 장만 남기고 판다. 받은 코인을 돌려준다
std::int64_t SellDuplicates(const Catalog& catalog, Club& club, const std::vector<PulledCard>& pulled);

std::string_view TierKo(Tier tier);

} // namespace kbu::cards

#pragma once

// 다이아몬드 클럽 시장과 교환소 (docs/31 §5.3·§5.4, docs/34 §4.9·§4.10).
//
// 시장: 카드마다 AI 사용자들이 사고파는 값이 날마다 움직인다. 값은 구단 시드·카드·날짜로 정해지는
// 길(같은 시드면 늘 같은 값)이라 따로 저장할 것이 없다. 시장 날짜는 경기를 마칠 때마다 하루 간다.
// 값이 튀지 않게: 기준값(등급·OVR·포지션)으로 돌아오려는 힘, 하루 ±15% 제한, 등급별 값 범위.
// 내 주문은 구단에 저장하고, 하루가 갈 때 그날 값이 닿으면 체결한다. 팔면 수수료 10%.
//
// 교환소: 베이스·노말·스페셜·레어만 넣어 교환 점수를 받고, 점수로 팩·교환 카드를 받는다.

#include "kbu/cards/club.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kbu::cards {

struct Season;

// 등급별 값 범위 (초기안): 베이스 5~200, 노말 25~1,000, 스페셜 100~3,000, 레어 500~15,000,
// 에픽 3,000~60,000, 레전더리 10,000~250,000. 최저값은 즉시 처분 값과 같다
struct PriceRange
{
    std::int64_t low = 0;
    std::int64_t high = 0;
};
PriceRange RangeOf(Tier tier);

inline constexpr double kSellFee = 0.10;   // 판매 수수료
inline constexpr double kDayLimit = 0.15;  // 하루 값 변동 한도
inline constexpr int kMaxOrders = 20;      // 한 번에 걸 수 있는 주문 수
inline constexpr std::size_t kKeepDeals = 30; // 남겨 두는 체결 기록

// 시장에서 사고팔 수 있는 카드인가 (보상 카드는 안 됨)
bool Tradable(const Card& card);

// 카드의 기준값: 등급 범위 안에서 OVR 이 높을수록, 포수·유격수·선발 투수일수록 비싸다
std::int64_t BaseValue(const Card& card);

// 값을 보기 좋은 단위로 맞춘다 (100 미만 1, 1,000 미만 5, 10,000 미만 25, 그 위 100)
std::int64_t RoundPrice(std::int64_t price);

// 수수료를 뗀 뒤 손에 쥐는 코인
std::int64_t AfterFee(std::int64_t price);

// 그날의 시세 (마감값·최저·최고)
struct MarketDay
{
    int day = 0;
    std::int64_t close = 0;
    std::int64_t low = 0;
    std::int64_t high = 0;
};

// day 날까지의 값 길에서 마지막 n 일 (앞이 오래된 날)
std::vector<MarketDay> History(const Card& card, std::uint64_t seed, int day, int n);
MarketDay DayOf(const Card& card, std::uint64_t seed, int day);

// 그날의 주문장: 사려는 값 높은 순 5줄, 팔려는 값 낮은 순 5줄 (값, 장수), 최근 거래 10건
struct OrderBook
{
    std::vector<std::pair<std::int64_t, int>> buys;
    std::vector<std::pair<std::int64_t, int>> sells;
    std::vector<std::int64_t> recent;
    std::int64_t BestBuy() const { return buys.empty() ? 0 : buys.front().first; }  // 바로 팔면 받는 값 (수수료 전)
    std::int64_t BestSell() const { return sells.empty() ? 0 : sells.front().first; } // 바로 사면 내는 값
    std::int64_t RecentAverage() const;
};
OrderBook BookOf(const Card& card, std::uint64_t seed, int day);

// 바로 사기 / 바로 팔기
Status BuyNow(const Catalog& catalog, Club& club, std::string_view cardId);
Status SellNow(const Catalog& catalog, Club& club, std::string_view cardId);

// 주문 걸기: 사려는 주문은 코인을, 팔려는 주문은 카드 한 장을 맡긴다. 카드마다 사기·팔기 하나씩
Status PlaceOrder(const Catalog& catalog, Club& club, std::string_view cardId, bool buy, std::int64_t price);
// 주문 취소: 맡긴 코인·카드를 돌려준다
Status CancelOrder(Club& club, std::size_t index);

// 하루를 보낸다: 그날 값이 닿은 주문을 체결하고, 체결된 것을 돌려준다
std::vector<MarketDeal> AdvanceMarket(const Catalog& catalog, Club& club);

// 편성에 든 마지막 한 장인가 (팔거나 넣을 수 없음)
bool LastInLineup(const Club& club, std::string_view cardId);

// ---- 교환소 ----

// 넣으면 받는 교환 점수 (초기안): 베이스 10, 노말 25, 스페셜 100, 레어 400. 에픽·레전더리는 0 (넣을 수 없음)
int ExchangeValue(Tier tier);

// 카드를 n장 넣는다. 보상 카드·에픽 이상·편성의 마지막 한 장은 안 된다
Status ExchangeCards(const Catalog& catalog, Club& club, std::string_view cardId, int count);

// 교환 점수로 받는 것
struct ExchangeOffer
{
    std::string id;     // pack:tier_normal, card:kbo:card:original82:p82954
    std::string nameKo;
    std::string pack;   // 팩이면 팩 id
    std::string card;   // 카드면 카드 id (한 번만 받는다)
    int cost = 0;
};
std::vector<ExchangeOffer> ExchangeOffers(const Season& season);
bool OfferTaken(const Club& club, const ExchangeOffer& offer);
Status TakeOffer(const Catalog& catalog, Club& club, const ExchangeOffer& offer);

} // namespace kbu::cards

#pragma once

#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/events.hpp"

#include <string>
#include <vector>

// 이벤트 출력 (12 §4.9): JSONL(기계용), 한국어 텍스트 중계 로그(사람용), 결정론 해시.
namespace kbu::match {

// 이벤트 1개 → JSON 한 줄 (끝에 줄바꿈 없음). 실수는 소수 3자리 고정 — 해시 안정성.
std::string EventToJson(const GameEvent& e);

std::string EventsToJsonl(const std::vector<GameEvent>& events);

// 이벤트 스트림 해시 (JSONL 텍스트의 FNV-1a 64). 같은 시드·데이터 = 같은 해시.
std::uint64_t EventHash(const std::vector<GameEvent>& events);

// 한국어 텍스트 중계 로그
std::string RenderTextLog(const data::LoadedPack& pack, const std::vector<GameEvent>& events);

// 박스스코어 표
std::string RenderBoxScore(const data::LoadedPack& pack, const BoxScore& box);

} // namespace kbu::match

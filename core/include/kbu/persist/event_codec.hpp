#pragma once

#include "kbu/base/result.hpp"
#include "kbu/match/events.hpp"

#include <string>
#include <vector>

// 경기 이벤트 바이너리 코덱 (15 §3 S3).
// 정수는 가변 길이(varint/zigzag), 실수는 ×1000 고정소수점. 이벤트 해시(JSONL 소수 3자리)와 같은 정밀도라
// 디코드한 이벤트의 해시는 원본과 같다. 결과 바이트열은 zstd 로 압축한다.
namespace kbu::persist {

constexpr std::uint8_t kEventCodecVersion = 1;

std::string EncodeEvents(const std::vector<match::GameEvent>& events);
Result<std::vector<match::GameEvent>> DecodeEvents(const std::string& bytes);

// zstd 압축/해제
std::string Compress(const std::string& raw, int level = 3);
Result<std::string> Decompress(const std::string& compressed);

// Encode + Compress / Decompress + Decode
std::string PackEvents(const std::vector<match::GameEvent>& events);
Result<std::vector<match::GameEvent>> UnpackEvents(const std::string& blob);

} // namespace kbu::persist

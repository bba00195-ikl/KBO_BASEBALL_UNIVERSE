#pragma once

#include <string_view>

namespace kbu {

// 코어 라이브러리 버전 문자열 (빌드·테스트 파이프라인 확인용 골격)
std::string_view CoreVersion();

} // namespace kbu

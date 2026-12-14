#pragma once

namespace kbu::detail {

// 불변식 위반 시 메시지를 출력하고 프로그램을 중단한다 (13 문서 §2.4).
[[noreturn]] void AssertFail(const char* expr, const char* file, int line, const char* message);

} // namespace kbu::detail

// 디버그·릴리스 모두 활성. 시뮬레이션 버그를 조용히 넘기지 않기 위함.
#define KBU_ASSERT(cond)                                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            ::kbu::detail::AssertFail(#cond, __FILE__, __LINE__, nullptr);                                             \
        }                                                                                                              \
    } while (0)

#define KBU_ASSERT_MSG(cond, msg)                                                                                      \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            ::kbu::detail::AssertFail(#cond, __FILE__, __LINE__, (msg));                                               \
        }                                                                                                              \
    } while (0)

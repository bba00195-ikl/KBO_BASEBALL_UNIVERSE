#include "kbu/base/assert.hpp"

#include <cstdio>
#include <cstdlib>

namespace kbu::detail {

void AssertFail(const char* expr, const char* file, int line, const char* message)
{
    std::fprintf(stderr, "KBU_ASSERT 실패: %s\n  위치: %s:%d\n", expr, file, line);
    if (message != nullptr) {
        std::fprintf(stderr, "  내용: %s\n", message);
    }
    std::fflush(stderr);
    std::abort();
}

} // namespace kbu::detail

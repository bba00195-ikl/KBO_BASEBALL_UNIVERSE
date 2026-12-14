#include "kbu/base/assert.hpp"

#include <cstdio>
#include <cstdlib>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// windows.h 뒤에 와야 한다
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

namespace kbu::detail {

namespace {

// 호출 스택 출력 (PDB 가 있으면 함수·파일·줄). 진단용이라 실패해도 조용히 넘어간다.
void PrintStack()
{
#if defined(_WIN32)
    void* frames[48];
    const USHORT n = CaptureStackBackTrace(2, 48, frames, nullptr);
    HANDLE proc = GetCurrentProcess();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    if (!SymInitialize(proc, nullptr, TRUE)) {
        return;
    }
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512];
    auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
    std::fprintf(stderr, "  호출 스택:\n");
    for (USHORT i = 0; i < n; ++i) {
        const DWORD64 addr = reinterpret_cast<DWORD64>(frames[i]);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 511;
        DWORD64 disp = 0;
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD lineDisp = 0;
        const bool hasSym = SymFromAddr(proc, addr, &disp, sym) != FALSE;
        const bool hasLine = SymGetLineFromAddr64(proc, addr, &lineDisp, &line) != FALSE;
        std::fprintf(stderr, "    #%u %s", static_cast<unsigned>(i), hasSym ? sym->Name : "?");
        if (hasLine) {
            std::fprintf(stderr, " (%s:%lu)", line.FileName, static_cast<unsigned long>(line.LineNumber));
        }
        std::fprintf(stderr, "\n");
    }
    SymCleanup(proc);
#endif
}

} // namespace

void AssertFail(const char* expr, const char* file, int line, const char* message)
{
    std::fprintf(stderr, "KBU_ASSERT 실패: %s\n  위치: %s:%d\n", expr, file, line);
    if (message != nullptr) {
        std::fprintf(stderr, "  내용: %s\n", message);
    }
    PrintStack();
    std::fflush(stderr);
#if defined(_MSC_VER)
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // 디버그 빌드의 중단 대화상자 없이 종료
#endif
    std::abort();
}

} // namespace kbu::detail

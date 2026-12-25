cmake_minimum_required(VERSION 3.28)
project(KboBaseballUniverse VERSION 0.0.1 LANGUAGES C CXX)

# 12 문서 §2 / 13 문서 §1: C++20, 예외·RTTI 미사용, 결정론적 부동소수점
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT MSVC)
    message(FATAL_ERROR "현재는 MSVC 빌드만 지원합니다 (08 문서 D3).")
endif()

# 모든 C++ 타깃(외부 라이브러리 포함)에 같은 예외·RTTI 설정을 적용해 ABI를 통일한다.
string(REGEX REPLACE "/EH[a-z]+" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(REGEX REPLACE "/GR" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
add_compile_options(
    "$<$<COMPILE_LANGUAGE:CXX>:/EHs-c-;/GR->"
    /utf-8 /fp:precise /permissive- "$<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>")
add_compile_definitions(_HAS_EXCEPTIONS=0)

# ---------------------------------------------------------------- 외부 라이브러리
include(FetchContent)
# 외부 라이브러리의 오래된 cmake_minimum_required 경고를 숨긴다.
set(CMAKE_WARN_DEPRECATED OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yyjson
    URL https://github.com/ibireme/yyjson/archive/refs/tags/0.10.0.zip
    URL_HASH SHA256=5c656e136327982a894844442d00624312215935e36169f04cafd88a8398789f
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
    URL_HASH SHA256=f179ec217f9b3b3f3c6e8b02d3e7eda997b49e4ce26d6b235c9053bec9c0bf9f
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(yyjson googletest)

# 5단계 (15 문서 S2·S3): SQLite 3 amalgamation (퍼블릭 도메인), zstd (BSD). 소스만 받아 직접 정적 라이브러리로 빌드한다.
FetchContent_Declare(sqlite3src
    URL https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip
    URL_HASH SHA256=1d3049dd0f830a025a53105fc79fd2ab9431aea99e137809d064d8ee8356b032
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(zstdsrc
    URL https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz
    URL_HASH SHA256=eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(sqlite3src)
if(NOT sqlite3src_POPULATED)
    FetchContent_Populate(sqlite3src)
endif()
FetchContent_GetProperties(zstdsrc)
if(NOT zstdsrc_POPULATED)
    FetchContent_Populate(zstdsrc)
endif()
add_library(kbu_sqlite3 STATIC ${sqlite3src_SOURCE_DIR}/sqlite3.c)
target_include_directories(kbu_sqlite3 PUBLIC ${sqlite3src_SOURCE_DIR})
target_compile_definitions(kbu_sqlite3 PRIVATE SQLITE_THREADSAFE=2 SQLITE_DEFAULT_FOREIGN_KEYS=1
    SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0)
# 언리얼 엔진도 SQLite 를 품고 있어, 패키지(한 덩어리 실행 파일)에서는 같은 이름끼리 엔진 것으로 묶인다.
# 우리 함수 이름에 kbu_ 를 붙여 섞이지 않게 한다 (save.cpp 는 sqlite3.h 앞에 이 헤더를 넣는다).
file(READ ${sqlite3src_SOURCE_DIR}/sqlite3.h KBU_SQLITE_HEADER)
string(REGEX MATCHALL "sqlite3_[a-z0-9_]+" KBU_SQLITE_NAMES "${KBU_SQLITE_HEADER}")
list(REMOVE_DUPLICATES KBU_SQLITE_NAMES)
set(KBU_SQLITE_RENAME "#pragma once\n")
foreach(name IN LISTS KBU_SQLITE_NAMES)
    string(APPEND KBU_SQLITE_RENAME "#define ${name} kbu_${name}\n")
endforeach()
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/kbu_sqlite/kbu_sqlite_rename.h CONTENT "${KBU_SQLITE_RENAME}")
target_include_directories(kbu_sqlite3 PUBLIC ${CMAKE_BINARY_DIR}/kbu_sqlite)
target_compile_options(kbu_sqlite3 PRIVATE /W0 /FIkbu_sqlite_rename.h)
file(GLOB KBU_ZSTD_SOURCES ${zstdsrc_SOURCE_DIR}/lib/common/*.c ${zstdsrc_SOURCE_DIR}/lib/compress/*.c
    ${zstdsrc_SOURCE_DIR}/lib/decompress/*.c)
add_library(kbu_zstd STATIC ${KBU_ZSTD_SOURCES})
target_include_directories(kbu_zstd PUBLIC ${zstdsrc_SOURCE_DIR}/lib)
target_compile_definitions(kbu_zstd PRIVATE ZSTD_DISABLE_ASM)
target_compile_options(kbu_zstd PRIVATE /W0)
# GoogleTest는 자체적으로 /EHsc, _HAS_EXCEPTIONS=1을 지정한다. 코어와 ABI를 맞추기 위해 이를 지우고
# 위의 전역 설정(예외·RTTI 끔)을 그대로 쓰게 한다.
set_target_properties(gtest gtest_main PROPERTIES COMPILE_FLAGS "")
# yyjson의 오래된 cmake_minimum_required 경고는 외부 코드이므로 무시한다.

# ---------------------------------------------------------------- 우리 타깃 공통 경고 설정
function(kbu_set_warnings target)
    target_compile_options(${target} PRIVATE /W4 /WX)
endfunction()

# ---------------------------------------------------------------- 타깃
file(GLOB_RECURSE KBU_CORE_SOURCES CONFIGURE_DEPENDS core/src/*.cpp)
file(GLOB_RECURSE KBU_CORE_HEADERS CONFIGURE_DEPENDS core/include/*.hpp)
add_library(kbu_core STATIC ${KBU_CORE_SOURCES} ${KBU_CORE_HEADERS})
target_include_directories(kbu_core PUBLIC core/include)
target_link_libraries(kbu_core PUBLIC yyjson PRIVATE kbu_sqlite3 kbu_zstd)
kbu_set_warnings(kbu_core)

add_executable(kbu_cli tools/cli/main.cpp tools/cli/universe_cmds.cpp tools/cli/play_cmd.cpp
    tools/cli/serve_cmd.cpp tools/cli/pace_cmd.cpp)
set_target_properties(kbu_cli PROPERTIES OUTPUT_NAME kbu)
target_link_libraries(kbu_cli PRIVATE kbu_core ws2_32)
kbu_set_warnings(kbu_cli)

# 6단계 (18 §5): 2D 클라이언트 kbu_play.exe — Dear ImGui (MIT) + DirectX 11. 소스만 받아 정적 라이브러리로 빌드한다.
FetchContent_Declare(imguisrc
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.8.zip
    URL_HASH SHA256=c17aa6abe51dda39b0ea503b855b4a819a30d3affa6d53fb887541c29d686b98
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(imguisrc)
if(NOT imguisrc_POPULATED)
    FetchContent_Populate(imguisrc)
endif()
add_library(kbu_imgui STATIC
    ${imguisrc_SOURCE_DIR}/imgui.cpp ${imguisrc_SOURCE_DIR}/imgui_draw.cpp ${imguisrc_SOURCE_DIR}/imgui_tables.cpp
    ${imguisrc_SOURCE_DIR}/imgui_widgets.cpp ${imguisrc_SOURCE_DIR}/imgui_demo.cpp
    ${imguisrc_SOURCE_DIR}/backends/imgui_impl_win32.cpp ${imguisrc_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)
target_include_directories(kbu_imgui PUBLIC ${imguisrc_SOURCE_DIR} ${imguisrc_SOURCE_DIR}/backends)
target_compile_options(kbu_imgui PRIVATE /W0)
target_link_libraries(kbu_imgui PUBLIC d3d11 dxgi d3dcompiler)

add_executable(kbu_play WIN32 tools/play/main.cpp tools/play/play_app.cpp tools/play/franchise.cpp)
target_link_libraries(kbu_play PRIVATE kbu_core kbu_imgui)
kbu_set_warnings(kbu_play)

enable_testing()
file(GLOB_RECURSE KBU_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(kbu_tests ${KBU_TEST_SOURCES})
target_compile_definitions(kbu_tests PRIVATE KBU_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(kbu_tests PRIVATE kbu_core GTest::gtest_main)
kbu_set_warnings(kbu_tests)
include(GoogleTest)
gtest_discover_tests(kbu_tests)

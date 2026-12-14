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
target_link_libraries(kbu_core PUBLIC yyjson)
kbu_set_warnings(kbu_core)

add_executable(kbu_cli tools/cli/main.cpp)
set_target_properties(kbu_cli PROPERTIES OUTPUT_NAME kbu)
target_link_libraries(kbu_cli PRIVATE kbu_core)
kbu_set_warnings(kbu_cli)

enable_testing()
file(GLOB_RECURSE KBU_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(kbu_tests ${KBU_TEST_SOURCES})
target_compile_definitions(kbu_tests PRIVATE KBU_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(kbu_tests PRIVATE kbu_core GTest::gtest_main)
kbu_set_warnings(kbu_tests)
include(GoogleTest)
gtest_discover_tests(kbu_tests)

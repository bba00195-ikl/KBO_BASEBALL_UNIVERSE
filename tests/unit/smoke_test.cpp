#include "kbu/base/version.hpp"

#include <gtest/gtest.h>
#include <yyjson.h>

// 빌드·테스트 파이프라인 확인용 (3단계)
TEST(Smoke_CoreVersion, ReturnsNonEmpty)
{
    EXPECT_FALSE(kbu::CoreVersion().empty());
}

TEST(Smoke_Yyjson, ParsesSimpleDocument)
{
    const char json[] = R"({"league":"test","teams":10})";
    yyjson_doc* doc = yyjson_read(json, sizeof(json) - 1, 0);
    ASSERT_NE(doc, nullptr);
    yyjson_val* teams = yyjson_obj_get(yyjson_doc_get_root(doc), "teams");
    EXPECT_EQ(yyjson_get_int(teams), 10);
    yyjson_doc_free(doc);
}

TEST(Smoke_Build, ExceptionsAndRttiDisabled)
{
#if defined(_CPPUNWIND) || defined(_CPPRTTI)
    FAIL() << "코어 빌드는 예외와 RTTI가 꺼져 있어야 합니다 (13 문서 R1, R2).";
#else
    SUCCEED();
#endif
}

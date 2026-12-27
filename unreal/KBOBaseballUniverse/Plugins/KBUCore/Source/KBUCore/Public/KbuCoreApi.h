#pragma once

// 코어 헤더는 이 파일로만 포함한다. UE 매크로(check, verify 등)·경고 설정과 부딪히지 않게 감싼다.
#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "kbu/domain/uniform.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/match/trajectory.hpp"
#include "kbu/persist/save.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/stats/stats.hpp"
#include "kbu/universe/universe.hpp"
THIRD_PARTY_INCLUDES_END

// 코어 문자열은 UTF-8
inline FString KbuToFString(const std::string& S)
{
	return FString(FUTF8ToTCHAR(S.c_str(), static_cast<int32>(S.size())));
}

// 등번호 글자 ("0", "02" 도). 미배정이면 빈 글
inline FString KbuUniform(int32 Number)
{
	return KbuToFString(kbu::domain::UniformText(Number));
}

inline std::string KbuToUtf8(const FString& S)
{
	const FTCHARToUTF8 Utf8(*S);
	return std::string(reinterpret_cast<const char*>(Utf8.Get()), static_cast<std::size_t>(Utf8.Length()));
}

// 좌표 변환 (docs/20 §3.6): 코어 +y 중견수·+x 1루 → UE +X 중견수·+Y 1루, 둘 다 cm·Z 위
inline FVector KbuToUe(double X, double Y, double Z)
{
	return FVector(Y, X, Z);
}
inline FVector KbuToUe(const kbu::match::Vec3& V)
{
	return FVector(V.y, V.x, V.z);
}
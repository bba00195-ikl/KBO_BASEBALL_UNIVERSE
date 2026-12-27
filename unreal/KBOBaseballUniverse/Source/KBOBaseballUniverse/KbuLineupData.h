#pragma once

#include "Fonts/SlateFontInfo.h"
#include "KbuSession.h"
#include "Styling/SlateBrush.h"
#include "kbu/universe/news.hpp"

namespace KbuLineup
{
using kbu::PlayerId;
using kbu::domain::Position;

FSlateFontInfo Hangul(int32 Size);
FSlateFontInfo Digits(int32 Size);
const FSlateBrush* Art(const FString& File); // data/ui/board 의 그림. 없으면 아무것도 그리지 않는 붓
const TCHAR* PositionWord(Position P);
FString Rate(double V);
const FSlateBrush* Logo(const kbu::data::LoadedPack& Pack, kbu::TeamId T);
const FSlateBrush* Face(const std::string& SourceId);
int32 BackNumber(const std::string& SourceId);
TArray<FString> Crew(uint32 Game);
FString English(const kbu::data::LoadedPack& Pack, kbu::TeamId T);
const TCHAR* PositionKey(Position P);
kbu::universe::CareerLine Season(UKbuSession* Session, PlayerId Id, bool bPitching);

inline bool Reached(const FKbuBoard& B, int32 Team, int32 Inning)
{
	return B.Inning > Inning || (B.Inning == Inning && (Team == 0 || !B.bTop));
}

// 지금까지 나온 이벤트를 한 번 훑어 둔 것 (이벤트 수가 바뀔 때만 다시 센다)
struct FTally
{
	const void* Key = nullptr;
	size_t Seen = size_t(-1);
	TArray<int32> Runs[2];
	int32 LastColumn[2] = {}; // 기존 12칸 고정 전광판의 마지막 칸
	int32 Decision = INDEX_NONE; // H, E, FC
	PlayerId LastThrower;
	int32 R[2] = {}, H[2] = {}, E[2] = {}, B[2] = {}, LOB[2] = {};
	PlayerId Order[2][9];
	Position Spot[2][9] = {};
	PlayerId Arm[2];                          // 팀마다 지금(마지막) 투수
	int32 T[2] = {}, Balls[2] = {}, Strikes[2] = {}, K[2] = {}; // 그 투수의 투구 수·볼·스트라이크·삼진
	int32 Next[2] = {};                        // 다음에 나올 타순 (0~8)
	int32 Pitches = 0;
	double Kmh = 0.0;
	TMap<uint32, TArray<FString>> Today;

	void Update(const UKbuSession* Session);
};
}

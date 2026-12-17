#pragma once

#include "KbuCoreApi.h"

// 승부처의 크기. 0 아님, 1 경기 후반 접전, 2 득점권, 3 만루
KBUCORE_API int32 KbuClutchLevel(const kbu::match::GameState& S);

struct FKbuOdds
{
	double Win = 0.0;
	double Tie = 0.0;
};

// 지금 점수·이닝·아웃·주자에서 Team(0 원정, 1 홈)이 이길 확률.
// 남은 타석마다 리그 평균 타자와 투수가 나온다고 보고 끝까지 계산한다 (두 팀의 실력 차이와 비는 넣지 않는다)
KBUCORE_API FKbuOdds KbuWinOdds(const kbu::match::GameState& S, int32 Team, int32 Regulation, int32 MaxInnings);

// 주자와 아웃에서 이닝이 끝날 때까지 나올 점수의 평균 (Bases: 1루 1, 2루 2, 3루 4)
KBUCORE_API double KbuRunsToCome(int32 Bases, int32 Outs);

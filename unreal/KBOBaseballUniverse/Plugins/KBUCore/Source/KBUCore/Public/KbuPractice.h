#pragma once

#include "KbuInput.h"

// 투구·타격 연습: 같은 엔진으로 1회초만 되풀이한다. 투구는 홈 팀, 타격은 원정 팀을 맡는다.

struct KBUCORE_API FKbuPracticeScore
{
	int32 Pitches = 0;
	int32 Strikes = 0; // 헛스윙·파울·타격 포함
	int32 Misses = 0;  // 헛스윙
	int32 Contacts = 0; // 파울·타격
	int32 Batters = 0;
	int32 Strikeouts = 0;
	int32 Walks = 0; // 사구 포함
	int32 Hits = 0;
	int32 Homers = 0;
	double BestKmh = 0.0; // 가장 빠른 타구

	void Add(const FKbuPracticeScore& O);
};

class KBUCORE_API FKbuPractice
{
public:
	bool bBatting = false;
	kbu::TeamId Mine;
	kbu::TeamId Rival;
	kbu::PlayerId Who;     // 내 투수 또는 내 타자. 비어 있으면 AI 선발·타선 전체
	kbu::PlayerId Against; // 타격 연습: 상대 투수. 비어 있으면 상대 선발진이 돌아가며 나온다

	int32 Side() const { return bBatting ? kbu::match::kAway : kbu::match::kHome; }
	kbu::match::GameSetup Setup(const FKbuCoreData& Data, uint64 Seed) const;
	kbu::match::ControlConfig Control() const;
	bool Over(const FKbuMatch& Match) const; // 화면에서 이번 묶음이 끝났다 (1회초, 타자 한 명이면 그 타석)
	FKbuPracticeScore Count(const FKbuMatch& Match) const; // 화면에 나온 것 중 이번 묶음만
};
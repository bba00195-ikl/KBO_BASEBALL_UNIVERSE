#pragma once

#include "KbuReplay.h"

// 팩·규정·보정값. 경기와 재생이 참조하므로 만든 뒤 옮기지 않는다
struct KBUCORE_API FKbuCoreData
{
	kbu::data::LoadedPack Pack;
	std::optional<kbu::rules::RuleSet> Rules;
	kbu::match::ModelParams Params;
	TUniquePtr<kbu::match::StatisticalModel> Model;

	static TSharedPtr<FKbuCoreData> Load(const FString& Directory, FString& OutError);
	static FString FindPackDirectory(); // 개발: 저장소 data/packs, 패키지: 실행 파일 옆 KbuData
};

// 경기 1개: 코어는 자기 스레드에서 앞서 달리고(InteractiveGame), 게임 스레드가 Tick 으로 받아 재생한다
class KBUCORE_API FKbuMatch
{
public:
	// InPack: 구단 운영 경기는 유니버스의 팩(그날 능력치)을 쓴다. 이 객체보다 오래 살아 있어야 한다
	explicit FKbuMatch(TSharedRef<FKbuCoreData> InData, const kbu::data::LoadedPack* InPack = nullptr);

	bool Start(const kbu::match::GameSetup& Setup, const kbu::match::ControlConfig& Control, FString& OutError,
		kbu::match::IEventSink* ExtraSink = nullptr);
	void Tick(double DeltaSec);

	FKbuReplay& Replay() { return Player; }
	kbu::match::InteractiveGame& Game() { return Core; }
	const FKbuCoreData& Data() const { return *CoreData; }
	const kbu::data::LoadedPack& Pack() const { return GamePack; }
	uint32 LastPitch() const { return NewestPitch; } // 코어가 마지막으로 던진 투구의 이벤트 번호
	bool Done() const { return bCoreDone && Player.CaughtUp(); } // 강우 중단처럼 GameEnd 없이 끝나기도 한다

private:
	TSharedRef<FKbuCoreData> CoreData;
	const kbu::data::LoadedPack& GamePack;
	kbu::match::InteractiveGame Core;
	FKbuReplay Player;
	uint32 NewestPitch = 0;
	bool bCoreDone = false;
	std::vector<kbu::match::GameEvent> Events;
	std::vector<kbu::match::PlayScript> Scripts;
};
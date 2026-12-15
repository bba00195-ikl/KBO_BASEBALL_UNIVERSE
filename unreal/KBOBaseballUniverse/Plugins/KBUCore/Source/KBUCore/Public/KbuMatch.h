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
	explicit FKbuMatch(TSharedRef<FKbuCoreData> InData);

	bool Start(const kbu::match::GameSetup& Setup, const kbu::match::ControlConfig& Control, FString& OutError,
		kbu::match::IEventSink* ExtraSink = nullptr);
	void Tick(double DeltaSec);

	FKbuReplay& Replay() { return Player; }
	kbu::match::InteractiveGame& Game() { return Core; }
	const FKbuCoreData& Data() const { return *CoreData; }
	bool Done() const { return Player.GameOver() && Player.CaughtUp(); }

private:
	TSharedRef<FKbuCoreData> CoreData;
	kbu::match::InteractiveGame Core;
	FKbuReplay Player;
	std::vector<kbu::match::GameEvent> Events;
	std::vector<kbu::match::PlayScript> Scripts;
};
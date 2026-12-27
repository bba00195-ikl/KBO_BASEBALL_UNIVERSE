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

struct FKbuHighlight
{
	uint32 PitchSeq = 0;
	FString Label;
};

// 경기 1개: 코어는 자기 스레드에서 앞서 달리고(InteractiveGame), 게임 스레드가 Tick 으로 받아 재생한다
class KBUCORE_API FKbuMatch
{
public:
	// InPack: 구단 운영 경기는 유니버스의 팩(그날 능력치)을 쓴다. 이 객체보다 오래 살아 있어야 한다
	explicit FKbuMatch(TSharedRef<FKbuCoreData> InData, const kbu::data::LoadedPack* InPack = nullptr);
	// 다이아몬드 클럽: 카드 선수를 붙인 팩을 이 경기가 갖고, 그 팩으로 계산 모형을 새로 만든다. Rules 가 있으면 그 규정 (빠른 도전 3이닝)
	FKbuMatch(TSharedRef<FKbuCoreData> InData, kbu::data::LoadedPack&& OwnedPack, const kbu::rules::RuleSet* InRules = nullptr);

	bool Start(const kbu::match::GameSetup& Setup, const kbu::match::ControlConfig& Control, FString& OutError,
		kbu::match::IEventSink* ExtraSink = nullptr);
	// 끝난 경기를 저장된 이벤트로 연다 (지난 경기 다시 보기). 처음부터 Done() 이고 다시보기·기록지만 쓴다
	bool Open(std::vector<kbu::match::GameEvent> InEvents, int32 Month, FString& OutError);
	bool Recorded() const { return Record.has_value(); }
	kbu::match::GameSetup Setup() const { return Record ? *Record : Core.CurrentSetup(); }
	void Tick(double DeltaSec);

	FKbuReplay& Replay() { return Player; }
	const FKbuReplay& Replay() const { return Player; }
	kbu::match::InteractiveGame& Game() { return Core; }
	const FKbuCoreData& Data() const { return *CoreData; }
	const kbu::data::LoadedPack& Pack() const { return GamePack; }
	// 이 요청 앞의 이벤트를 화면이 모두 받았다. 코어는 다른 스레드라 Tick 직후에 멈추면 요청이 이벤트보다 먼저 보인다
	bool Received(uint64 RequestSeq) const { return AskedSeq == RequestSeq; }
	uint32 LastPitch() const { return NewestPitch; } // 코어가 마지막으로 던진 투구의 이벤트 번호
	// 다시보기: 화면에 나온 이벤트만으로 새 재생을 만들어 그 투구 직전으로 돌려 놓는다. 끝나면 CaughtUp()
	TSharedPtr<FKbuReplay> MakeClip(uint32 PitchSeq) const;
	TArray<FKbuHighlight> Highlights() const; // 홈런·득점·병살·만루 삼진 (일어난 순서)
	uint32 LastPlayPitch() const;             // 마지막으로 끝난 타석의 마지막 투구 (0 = 없음)
	bool HomeBatsOnly() const { return OwnRules && OwnRules->game.homeBatsOnly; } // 쇼다운: 홈만 공격
	bool Done() const { return bCoreDone && Player.CaughtUp(); } // 강우 중단처럼 GameEnd 없이 끝나기도 한다

private:
	TSharedRef<FKbuCoreData> CoreData;
	TUniquePtr<kbu::data::LoadedPack> OwnPack; // 다이아몬드 클럽 경기만
	std::optional<kbu::rules::RuleSet> OwnRules;
	const kbu::data::LoadedPack& GamePack;
	TUniquePtr<kbu::match::StatisticalModel> OwnModel;
	kbu::match::InteractiveGame Core;
	FKbuReplay Player;
	uint32 NewestPitch = 0;
	std::optional<uint64> AskedSeq; // 마지막 Tick 이 이벤트를 꺼내기 전에 본 요청
	bool bCoreDone = false;
	std::optional<kbu::match::GameSetup> Record;
	std::vector<kbu::match::GameEvent> Events;
	std::vector<kbu::match::PlayScript> Scripts;
	std::vector<kbu::match::PlayScript> AllScripts;
};
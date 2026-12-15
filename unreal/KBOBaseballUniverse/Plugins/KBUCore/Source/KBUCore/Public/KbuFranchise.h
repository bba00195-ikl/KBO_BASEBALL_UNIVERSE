#pragma once

#include "KbuMatch.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

// 구단 운영 (docs/20 §3.2 UKbuUniverseSubsystem 의 본체, 6단계 18 M3 과 같은 규칙).
// 시즌 진행은 별도 스레드에서 하고, 우리 경기가 시작되면 그 스레드가 멈춰 화면이 경기를 다 보여 줄 때까지 기다린다.

enum class EKbuAdvance : uint8
{
	Day,
	NextGame,     // 다음 우리 경기까지
	Week,
	RegularEnd,   // 정규시즌 끝까지
	NextSeason,   // 다음 시즌 개막까지
};

enum class EKbuLive : uint8
{
	Play,
	Watch,
	Auto, // 결과만
};

class KBUCORE_API FKbuFranchise
{
public:
	~FKbuFranchise();

	static TSharedPtr<FKbuFranchise> Create(TSharedRef<FKbuCoreData> Data, kbu::TeamId Team, uint64 Seed, const FString& SaveFile, FString& OutError);
	static TSharedPtr<FKbuFranchise> Open(TSharedRef<FKbuCoreData> Data, const FString& SaveFile, FString& OutError);

	bool Save(FString& OutMessage); // 진행 중에는 실패한다
	bool Advance(EKbuAdvance Mode);
	void CancelAdvance() { bCancel = true; } // 그날까지 하고 멈춘다
	bool Advancing() const { return bAdvancing; }

	// 게임 스레드가 매 프레임 확인한다. 우리 경기가 새로 시작됐으면 한 번만 돌려준다
	TSharedPtr<FKbuMatch> TakeLiveMatch();
	void FinishLiveMatch(); // 화면이 경기를 다 보여 줬다. 넘겨준 FKbuMatch 는 부르기 전에 놓는다 (유니버스 팩을 참조한다)

	kbu::match::ControlConfig MyControl; // 우리 팀 칸(MySide)을 정하기 전의 설정: [0] 만 쓴다
	std::atomic<EKbuLive> Live{EKbuLive::Play};

	// 아래는 진행 중이 아닐 때(또는 우리 경기 화면 중 읽기만) 쓴다
	const kbu::universe::Universe& World() const { return *Uni; }
	kbu::TeamId Team() const { return MyTeam; }
	const FString& SaveFile() const { return File; }
	FString Command(const std::string& Name, const std::vector<std::string>& Args); // 구단 명령. 결과 문장을 돌려준다
	const kbu::stats::SeasonReport& Report(); // 올해 1군 기록 (경기 수가 바뀔 때만 다시 계산)
	TArray<FString> Notices() const;
	FString Status() const; // 마지막 진행·저장 결과

private:
	class FBridge;
	FKbuFranchise(TSharedRef<FKbuCoreData> Data, std::unique_ptr<kbu::universe::Universe> World, const FString& SaveFile);
	void Run(EKbuAdvance Mode);
	void Stop();
	std::size_t OurGames() const;

	TSharedRef<FKbuCoreData> CoreData;
	std::unique_ptr<kbu::universe::Universe> Uni;
	kbu::TeamId MyTeam;
	FString File;
	TUniquePtr<FBridge> Bridge;

	std::thread Worker;
	std::atomic<bool> bAdvancing{false};
	std::atomic<bool> bCancel{false};
	std::atomic<bool> bStopping{false};
	mutable std::mutex Lock; // 아래 값
	std::condition_variable Changed;
	bool bShown = true; // 화면이 우리 경기를 다 보여 줌
	TSharedPtr<FKbuMatch> Playing; // 화면에 넘긴 경기
	TArray<FString> News;
	FString Message;

	std::optional<kbu::stats::SeasonReport> Cache;
	std::size_t CacheGames = 0;
	int32 CacheYear = 0;
};

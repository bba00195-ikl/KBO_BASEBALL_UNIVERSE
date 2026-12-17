#pragma once

#include "KbuMatch.h"

#include "kbu/universe/news.hpp"

#include <atomic>
#include <map>
#include <optional>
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

// 선수 한 명의 한 시즌 (리그별)
struct FKbuYearLine
{
	int32 Year = 0;
	int32 League = 0; // 0 1군, 1 퓨처스
	kbu::TeamId Team;
	kbu::stats::BattingStats Bat;
	kbu::stats::PitchingStats Pit;
	double Wrc = 0.0;
	double Fip = 0.0;
	double BatWar = 0.0;
	double PitWar = 0.0;
};

// 저장 파일 목록의 한 줄
struct FKbuSaveInfo
{
	bool bGood = false;
	FString Team;
	FString Date;   // 게임 안 날짜
	FString Saved;  // 저장한 시각
};

class KBUCORE_API FKbuFranchise
{
public:
	~FKbuFranchise();

	static TSharedPtr<FKbuFranchise> Create(TSharedRef<FKbuCoreData> Data, kbu::TeamId Team, uint64 Seed, const FString& SaveFile, FString& OutError);
	static TSharedPtr<FKbuFranchise> Open(TSharedRef<FKbuCoreData> Data, const FString& SaveFile, FString& OutError);

	// 저장 파일 관리. Backup 0 은 저장 파일 자체, 1~3 은 그 전 저장 (1 이 가장 최근)
	static constexpr int32 Backups = 3;
	static FKbuSaveInfo Peek(const FString& SaveFile, int32 Backup = 0);
	static bool SwapBackup(const FString& SaveFile, int32 Backup, FString& OutMessage); // 지금 저장과 자리를 바꾼다 (되돌린 것을 다시 되돌릴 수 있다)
	static bool Remove(const FString& SaveFile, FString& OutMessage); // 그 전 저장까지 모두 지운다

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
	const kbu::stats::SeasonReport& Report(int32 League = 0); // 올해 기록 (경기 수가 바뀔 때만 다시 계산)
	const kbu::stats::SeasonReport& Report(int32 Year, int32 League); // 그해 기록 (보관된 시즌이면 한 번만 계산해 둔다)
	std::vector<FKbuYearLine> Career(kbu::PlayerId Id); // 지난 시즌과 올해, 1군과 퓨처스 (연도 순)
	const kbu::universe::NewsDesk& Desk() const { return Reporter; } // 새 소식, 통산 순위 (실제 기록 포함)
	const kbu::universe::RealSeasons& RealYears() const { return Old; } // 1982년부터 운영 전까지의 실제 연도별 기록
	std::vector<kbu::universe::NewsItem> GameNews(kbu::GameId Id, const FKbuMatch& Match) const; // 한 경기의 소식. 아직 진행 중인 날의 경기는 미리 계산한다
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
	kbu::universe::NewsDesk Reporter;
	kbu::universe::RealSeasons Old;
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

	std::optional<kbu::stats::SeasonReport> Cache[2];
	std::size_t CacheGames[2] = {};
	int32 CacheYear[2] = {};
	std::map<uint32, std::vector<FKbuYearLine>> Past; // 선수 → 지난 시즌
	std::map<std::pair<int32, int32>, kbu::stats::SeasonReport> PastReports; // 연도·리그
	std::size_t PastSeasons = 0;                      // Past 에 넣은 보관 시즌 수
};

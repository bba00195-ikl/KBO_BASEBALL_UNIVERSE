#include "KbuFranchise.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

using namespace kbu::match;
using kbu::universe::LeagueSeason;
using kbu::universe::Phase;
using kbu::universe::Universe;

namespace
{
std::filesystem::path ToPath(const FString& S)
{
	return std::filesystem::path(*S);
}
} // namespace

// 진행 스레드 ↔ 화면. BeginLiveGame·LiveSink·EndLiveGame 은 진행 스레드에서 불린다
class FKbuFranchise::FBridge : public kbu::universe::ILiveGame
{
public:
	explicit FBridge(FKbuFranchise& InOwner) : Owner(InOwner) {}

	IHumanController* BeginLiveGame(const GameSetup& Setup, const kbu::league::ScheduledGame&) override
	{
		const EKbuLive Mode = Owner.Live;
		if (Mode == EKbuLive::Auto || Owner.bCancel || Owner.bStopping)
		{
			return nullptr;
		}
		ControlConfig Control;
		if (Mode == EKbuLive::Play)
		{
			const int32 Side = Setup.away.team == Owner.MyTeam ? kAway : kHome;
			const ControlConfig& Mine = Owner.MyControl;
			Control = Mine;
			Control.pitching = Control.batting = Control.tactics = Control.running = {false, false};
			Control.pitching[Side] = Mine.pitching[0];
			Control.batting[Side] = Mine.batting[0];
			Control.tactics[Side] = Mine.tactics[0];
			Control.running[Side] = Mine.running[0];
			Control.pace = true;
		}
		Active = MakeShared<FKbuMatch>(Owner.CoreData, &Owner.Uni->Pack());
		Active->Game().EnablePlayScripts(true);
		Active->Game().BeginExternal(Setup, Control);
		const std::lock_guard<std::mutex> Guard(Owner.Lock);
		Owner.bShown = false;
		Ready = Active;
		return Active->Game().Human();
	}

	IEventSink* LiveSink() override { return Active ? Active->Game().Sink() : nullptr; }
	IPlayScriptSink* LiveScripts() override { return Active ? Active->Game().Scripts() : nullptr; }

	void EndLiveGame(const kbu::Result<GameSummary>& Result) override
	{
		if (!Active)
		{
			return;
		}
		Active->Game().EndExternal(Result);
		std::unique_lock<std::mutex> Guard(Owner.Lock);
		Owner.Changed.wait(Guard, [this] { return Owner.bShown || Owner.bStopping; });
		Active.Reset();
		Ready.Reset();
	}

	TSharedPtr<FKbuMatch> Active; // 진행 스레드
	TSharedPtr<FKbuMatch> Ready;  // 화면이 아직 가져가지 않은 경기 (Lock)

private:
	FKbuFranchise& Owner;
};

FKbuFranchise::FKbuFranchise(TSharedRef<FKbuCoreData> Data, std::unique_ptr<Universe> World, const FString& SaveFile)
	: CoreData(Data), Uni(std::move(World)), File(SaveFile), Bridge(MakeUnique<FBridge>(*this))
{
	MyControl.pitching[0] = MyControl.batting[0] = MyControl.tactics[0] = MyControl.running[0] = true;
	Uni->SetLiveGame(Bridge.Get());
}

FKbuFranchise::~FKbuFranchise()
{
	Stop();
}

TSharedPtr<FKbuFranchise> FKbuFranchise::Create(TSharedRef<FKbuCoreData> Data, kbu::TeamId Team, uint64 Seed, const FString& SaveFile, FString& OutError)
{
	auto World = Universe::Create(ToPath(FKbuCoreData::FindPackDirectory()), Seed, 0);
	if (!World)
	{
		OutError = KbuToFString(World.GetError().message);
		return nullptr;
	}
	TSharedPtr<FKbuFranchise> Out = MakeShareable(new FKbuFranchise(Data, std::move(World).Value(), SaveFile));
	Out->MyTeam = Team;
	for (const auto& [Name, Args] : std::vector<std::pair<std::string, std::vector<std::string>>>{{"control", {"on"}}, {"delegate", {"game", "user"}}})
	{
		if (const auto R = Out->Uni->UserCommandRun(Team, Name, Args); !R)
		{
			OutError = KbuToFString(R.GetError().message);
			return nullptr;
		}
	}
	Out->News.Add(KbuToFString(Out->Uni->Pack().GetTeam(Team).nameKo) + TEXT(" 감독으로 부임했습니다."));
	IFileManager::Get().Delete(*SaveFile, false, false, true); // 새 세계는 같은 이름의 예전 저장을 덮어쓴다 (예비본은 남는다)
	return Out->Save(OutError) ? Out : nullptr;
}

TSharedPtr<FKbuFranchise> FKbuFranchise::Open(TSharedRef<FKbuCoreData> Data, const FString& SaveFile, FString& OutError)
{
	kbu::persist::LoadOptions Options;
	Options.packDir = ToPath(FKbuCoreData::FindPackDirectory());
	auto World = kbu::persist::LoadUniverse(ToPath(SaveFile), Options);
	if (!World)
	{
		OutError = KbuToFString(World.GetError().message);
		return nullptr;
	}
	TSharedPtr<FKbuFranchise> Out = MakeShareable(new FKbuFranchise(Data, std::move(World).Value(), SaveFile));
	for (const kbu::TeamId T : Out->Uni->Pack().TopTeams())
	{
		if (Out->World().User(T) != nullptr)
		{
			Out->MyTeam = T;
			Out->Message = TEXT("불러왔습니다: ") + SaveFile;
			return Out;
		}
	}
	OutError = TEXT("이 저장 파일에는 사용자 구단이 없습니다");
	return nullptr;
}

bool FKbuFranchise::Save(FString& OutMessage)
{
	if (bAdvancing)
	{
		OutMessage = TEXT("진행 중에는 저장할 수 없습니다");
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	const auto Saved = kbu::persist::SaveUniverse(*Uni, ToPath(File));
	OutMessage = Saved ? TEXT("저장했습니다: ") + File : TEXT("저장 실패: ") + KbuToFString(Saved.GetError().message);
	const std::lock_guard<std::mutex> Guard(Lock);
	Message = OutMessage;
	return Saved.Ok();
}

std::size_t FKbuFranchise::OurGames() const
{
	const auto& Games = Uni->State().games;
	return static_cast<std::size_t>(std::count_if(Games.begin(), Games.end(), [this](const auto& G) { return G.away == MyTeam || G.home == MyTeam; }));
}

bool FKbuFranchise::Advance(EKbuAdvance Mode)
{
	if (bAdvancing)
	{
		return false;
	}
	if (Worker.joinable())
	{
		Worker.join();
	}
	bCancel = false;
	bAdvancing = true;
	Worker = std::thread([this, Mode] { Run(Mode); });
	return true;
}

void FKbuFranchise::Run(EKbuAdvance Mode)
{
	Universe& U = *Uni;
	TArray<FString> Notes;
	const int32 StartYear = U.State().year;
	const std::size_t Before = OurGames();
	kbu::Status Result = kbu::Status::Success();
	for (int32 Day = 0; Day < 400 && Result.Ok() && !bCancel && !bStopping; ++Day)
	{
		const std::size_t Mark = U.State().games.size();
		Result = U.AdvanceDay();
		for (const std::string& N : U.Notices())
		{
			if (N.find("우천") == std::string::npos)
			{
				Notes.Add(KbuToFString(N));
			}
		}
		for (std::size_t I = Mark; I < U.State().games.size(); ++I)
		{
			const auto& G = U.State().games[I];
			if (G.away != MyTeam && G.home != MyTeam)
			{
				continue;
			}
			const bool bHome = G.home == MyTeam;
			const int32 Mine = bHome ? G.homeRuns : G.awayRuns;
			const int32 Theirs = bHome ? G.awayRuns : G.homeRuns;
			Notes.Add(FString::Printf(TEXT("%s %s %s %d:%d %s"), *KbuToFString(G.date.ToString()), bHome ? TEXT("홈") : TEXT("원정"),
				*KbuToFString(U.Pack().GetTeam(bHome ? G.away : G.home).nameKo), Mine, Theirs,
				G.tie ? TEXT("무") : Mine > Theirs ? TEXT("승") : TEXT("패")));
		}
		const LeagueSeason* Season = U.Season(0);
		const Phase Now = Season != nullptr ? Season->phase : Phase::Offseason;
		if (Mode == EKbuAdvance::Day || (Mode == EKbuAdvance::NextGame && OurGames() > Before) || (Mode == EKbuAdvance::Week && Day >= 6) ||
			(Mode == EKbuAdvance::RegularEnd && Now != Phase::Preseason && Now != Phase::Regular) ||
			(Mode == EKbuAdvance::NextSeason && U.State().year > StartYear && Now == Phase::Regular))
		{
			break;
		}
	}
	// 저장은 하루 단위 (사용자 결정 2026-12-15): 진행이 끝날 때마다 자동 저장
	FString Saved;
	if (Result.Ok())
	{
		const auto S = kbu::persist::SaveUniverse(U, ToPath(File));
		Saved = S ? TEXT("자동 저장: ") + File : TEXT("자동 저장 실패: ") + KbuToFString(S.GetError().message);
	}
	const std::lock_guard<std::mutex> Guard(Lock);
	News.Append(Notes);
	if (News.Num() > 300)
	{
		News.RemoveAt(0, News.Num() - 300);
	}
	Message = Result.Ok() ? Saved : TEXT("진행 오류: ") + KbuToFString(Result.GetError().message);
	bAdvancing = false;
}

void FKbuFranchise::Stop()
{
	bStopping = true;
	{
		const std::lock_guard<std::mutex> Guard(Lock);
		if (Bridge->Ready) // 화면이 가져가지 않은 경기는 AI 로 끝낸다
		{
			Bridge->Ready->Game().DelegateAll();
		}
		if (Playing)
		{
			Playing->Game().DelegateAll();
		}
	}
	Changed.notify_all();
	if (Worker.joinable())
	{
		Worker.join();
	}
}

TSharedPtr<FKbuMatch> FKbuFranchise::TakeLiveMatch()
{
	const std::lock_guard<std::mutex> Guard(Lock);
	if (Bridge->Ready)
	{
		Playing = MoveTemp(Bridge->Ready);
		Bridge->Ready.Reset();
		return Playing;
	}
	return nullptr;
}

void FKbuFranchise::FinishLiveMatch()
{
	{
		const std::lock_guard<std::mutex> Guard(Lock);
		Playing.Reset();
		bShown = true;
	}
	Changed.notify_all();
}

FString FKbuFranchise::Command(const std::string& Name, const std::vector<std::string>& Args)
{
	if (bAdvancing)
	{
		return TEXT("시즌 진행 중에는 바꿀 수 없습니다");
	}
	const auto R = Uni->UserCommandRun(MyTeam, Name, Args);
	const std::lock_guard<std::mutex> Guard(Lock);
	Message = KbuToFString(R ? R.Value() : R.GetError().message);
	return Message;
}

const kbu::stats::SeasonReport& FKbuFranchise::Report()
{
	const LeagueSeason* Season = Uni->Season(0);
	const std::size_t N = Uni->State().games.size();
	if (!Cache || CacheGames != N || CacheYear != Uni->State().year)
	{
		Cache = Season != nullptr ? kbu::stats::BuildSeasonReport(Season->regularBook, Uni->StatsParams()) : kbu::stats::SeasonReport{};
		CacheGames = N;
		CacheYear = Uni->State().year;
	}
	return *Cache;
}

TArray<FString> FKbuFranchise::Notices() const
{
	const std::lock_guard<std::mutex> Guard(Lock);
	return News;
}

FString FKbuFranchise::Status() const
{
	const std::lock_guard<std::mutex> Guard(Lock);
	return Message;
}

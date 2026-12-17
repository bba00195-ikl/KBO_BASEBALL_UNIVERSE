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

// 실제 기록 파일. 개발: 저장소 data/records, 패키지: 실행 파일 옆 KbuData/records. 없으면 빈 이름
FString RecordFile(const TCHAR* Name)
{
	const FString Directory = FKbuCoreData::FindPackDirectory();
	for (const TCHAR* Up : {TEXT("../../records"), TEXT("../records")})
	{
		const FString Full = FPaths::ConvertRelativePathToFull(Directory / Up / Name);
		if (FPaths::FileExists(Full))
		{
			return Full;
		}
	}
	return FString();
}

// 없거나 읽지 못하면 게임 안 기록만 센다
std::shared_ptr<const kbu::universe::RealHistory> LoadRecords(const kbu::data::LoadedPack& Pack)
{
	auto Real = kbu::universe::LoadRealHistory(ToPath(RecordFile(TEXT("kbo_history.json"))), Pack);
	return Real ? std::make_shared<const kbu::universe::RealHistory>(std::move(Real).Value()) : nullptr;
}

kbu::universe::RealSeasons LoadYears(const kbu::data::LoadedPack& Pack)
{
	auto Real = kbu::universe::LoadRealSeasons(ToPath(RecordFile(TEXT("kbo_years.json"))), Pack);
	return Real ? std::move(Real).Value() : kbu::universe::RealSeasons();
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
	: CoreData(Data), Uni(std::move(World)), Reporter(LoadRecords(Uni->Pack())), Old(LoadYears(Uni->Pack())), File(SaveFile), Bridge(MakeUnique<FBridge>(*this))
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
	Out->Reporter.Update(*Out->Uni);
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
			const int32 Year = Out->World().State().year;
			Out->Reporter.Update(*Out->Uni);
			if (Out->World().State().date < kbu::calendar::Date::FromYmd(Year, 4, 1))
			{
				// 지난겨울 이적 소식은 저장소에만 있다
				if (auto Deals = kbu::persist::LoadDeals(ToPath(SaveFile), kbu::calendar::Date::FromYmd(Year - 1, 11, 1)))
				{
					auto List = std::move(Deals).Value();
					List.erase(std::remove_if(List.begin(), List.end(), [Year](const auto& D) { return D.date.Year() >= Year; }), List.end());
					Out->Reporter.AddPastDeals(*Out->Uni, List);
				}
			}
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
	bool bAsked = false;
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
		Reporter.Update(U);
		for (const auto& N : Reporter.Fresh())
		{
			const bool bMine = std::find(N.teams.begin(), N.teams.end(), MyTeam) != N.teams.end();
			if (N.kind == kbu::universe::NewsKind::Record && (bMine ? N.achievement || N.weight >= 2 : N.weight >= 3))
			{
				Notes.Add(KbuToFString(N.date.ToString()) + TEXT(" ★ ") + KbuToFString(N.title));
			}
		}
		const LeagueSeason* Season = U.Season(0);
		const Phase Now = Season != nullptr ? Season->phase : Phase::Offseason;
		if (Mode == EKbuAdvance::Day || (Mode == EKbuAdvance::NextGame && OurGames() > Before) || (Mode == EKbuAdvance::Week && Day >= 6) ||
			(Mode == EKbuAdvance::RegularEnd && Now != Phase::Preseason && Now != Phase::Regular) ||
			(Mode == EKbuAdvance::NextSeason && U.State().year > StartYear && Now == Phase::Regular))
		{
			break;
		}
		// 답해야 할 제안이 새로 왔거나 내일이 기한이면 멈춘다 (그냥 지나가면 AI 판단대로 정해진다)
		const auto& S = U.State();
		bAsked = std::any_of(S.decisions.begin(), S.decisions.end(), [&](const auto& D) { return D.team == MyTeam && D.answer < 0 && (S.date - D.created <= 1 || D.deadline - S.date <= 1); });
		if (bAsked)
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
	Message = Result.Ok() ? (bAsked ? TEXT("답을 기다리는 제안이 있어 멈췄습니다. 홈에서 수락이나 거절을 골라 주세요") : Saved) : TEXT("진행 오류: ") + KbuToFString(Result.GetError().message);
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

const kbu::stats::SeasonReport& FKbuFranchise::Report(int32 League)
{
	const LeagueSeason* Season = Uni->Season(League);
	const std::size_t N = Uni->State().games.size();
	if (!Cache[League] || CacheGames[League] != N || CacheYear[League] != Uni->State().year)
	{
		Cache[League] = Season != nullptr ? kbu::stats::BuildSeasonReport(Season->regularBook, Uni->StatsParams()) : kbu::stats::SeasonReport{};
		CacheGames[League] = N;
		CacheYear[League] = Uni->State().year;
	}
	return *Cache[League];
}

const kbu::stats::SeasonReport& FKbuFranchise::Report(int32 Year, int32 League)
{
	if (const auto It = PastReports.find({Year, League}); It != PastReports.end())
	{
		return It->second;
	}
	for (const auto& A : Uni->State().archives)
	{
		if (A.year == Year && A.league == League)
		{
			return PastReports[{Year, League}] = kbu::stats::BuildSeasonReport(A.regular, Uni->StatsParams());
		}
	}
	return Report(League);
}

std::vector<FKbuYearLine> FKbuFranchise::Career(kbu::PlayerId Id)
{
	auto Line = [](const kbu::stats::PlayerReport& R, int32 Year, int32 League)
	{
		return FKbuYearLine{Year, League, R.teams.empty() ? kbu::TeamId() : R.teams.back(), R.bat, R.pit, R.wrcPlus, R.fip, R.batterWar, R.pitcherWar};
	};
	const auto& Archives = Uni->State().archives;
	for (; PastSeasons < Archives.size(); ++PastSeasons)
	{
		const auto& A = Archives[PastSeasons];
		if (A.league > 1)
		{
			continue;
		}
		for (const auto& R : kbu::stats::BuildSeasonReport(A.regular, Uni->StatsParams()).players)
		{
			Past[R.player.value].push_back(Line(R, A.year, A.league));
		}
	}
	std::vector<FKbuYearLine> Out;
	if (const auto It = Past.find(Id.value); It != Past.end())
	{
		Out = It->second;
	}
	const int32 Year = Uni->State().year;
	for (int32 League = 0; League < 2; ++League)
	{
		const bool bArchived = std::any_of(Archives.begin(), Archives.end(), [&](const auto& A) { return A.year == Year && A.league == League; });
		const auto* R = bArchived ? nullptr : Report(League).Find(Id);
		if (R && (R->bat.g > 0 || R->pit.g > 0))
		{
			Out.push_back(Line(*R, Year, League));
		}
	}
	std::stable_sort(Out.begin(), Out.end(), [](const auto& A, const auto& B) { return A.Year != B.Year ? A.Year < B.Year : A.League < B.League; });
	return Out;
}

namespace
{
FString BackupName(const FString& SaveFile, int32 Backup)
{
	return Backup > 0 ? SaveFile + FString::Printf(TEXT(".bak%d"), Backup) : SaveFile;
}
} // namespace

FKbuSaveInfo FKbuFranchise::Peek(const FString& SaveFile, int32 Backup)
{
	FKbuSaveInfo Out;
	const FString Name = BackupName(SaveFile, Backup);
	if (const auto Info = kbu::persist::PeekSave(ToPath(Name)))
	{
		Out.bGood = true;
		Out.Team = KbuToFString(Info.Value().team);
		Out.Date = KbuToFString(Info.Value().date);
		const FDateTime At = IFileManager::Get().GetTimeStamp(*Name) + (FDateTime::Now() - FDateTime::UtcNow());
		Out.Saved = FString::Printf(TEXT("%d월 %d일 %02d:%02d"), At.GetMonth(), At.GetDay(), At.GetHour(), At.GetMinute());
	}
	return Out;
}

bool FKbuFranchise::SwapBackup(const FString& SaveFile, int32 Backup, FString& OutMessage)
{
	auto& Files = IFileManager::Get();
	const FString Old = BackupName(SaveFile, Backup);
	const FString Hold = SaveFile + TEXT(".swap");
	const FKbuSaveInfo Info = Peek(SaveFile, Backup);
	if (Backup < 1 || Backup > Backups || !Info.bGood)
	{
		OutMessage = TEXT("그 저장을 읽을 수 없습니다");
		return false;
	}
	if (!Files.Move(*Hold, *SaveFile, false))
	{
		OutMessage = TEXT("되돌리지 못했습니다 (파일을 쓸 수 없음)");
		return false;
	}
	if (!Files.Move(*SaveFile, *Old, false))
	{
		Files.Move(*SaveFile, *Hold, false); // 원래대로
		OutMessage = TEXT("되돌리지 못했습니다 (파일을 쓸 수 없음)");
		return false;
	}
	Files.Move(*Old, *Hold, false);
	OutMessage = Info.Date + TEXT(" 저장으로 되돌렸습니다");
	return true;
}

bool FKbuFranchise::Remove(const FString& SaveFile, FString& OutMessage)
{
	auto& Files = IFileManager::Get();
	if (!Files.Delete(*SaveFile, true, false, true))
	{
		OutMessage = TEXT("지우지 못했습니다: ") + SaveFile;
		return false;
	}
	for (int32 I = 1; I <= Backups; ++I)
	{
		Files.Delete(*BackupName(SaveFile, I), false, false, true);
	}
	OutMessage = TEXT("지웠습니다: ") + FPaths::GetCleanFilename(SaveFile);
	return true;
}

std::vector<kbu::universe::NewsItem> FKbuFranchise::GameNews(kbu::GameId Id, const FKbuMatch& Match) const
{
	std::vector<kbu::universe::NewsItem> Out;
	if (Id.IsValid())
	{
		for (const auto& N : Reporter.Items())
		{
			if (N.game == Id)
			{
				Out.push_back(N);
			}
		}
		return Out;
	}
	// 방금 끝난 우리 경기: 진행 스레드는 화면이 닫힐 때까지 멈춰 있어 읽어도 된다
	const auto& Events = Match.Replay().ShownEvents();
	const BoxScore Box = BuildBoxScore(Events);
	const LeagueSeason* Season = Uni->Season(0);
	if (!Box.finished || Season == nullptr)
	{
		return Out;
	}
	const auto Setup = Match.Setup();
	kbu::universe::GameRecord G;
	G.year = Uni->State().year;
	G.date = Uni->State().date;
	G.away = Setup.away.team;
	G.home = Setup.home.team;
	G.type = Season->phase == Phase::Postseason ? kbu::league::GameType::Postseason : Season->phase == Phase::Tiebreak ? kbu::league::GameType::Tiebreak : kbu::league::GameType::Regular;
	G.awayRuns = Box.teams[0].runs;
	G.homeRuns = Box.teams[1].runs;
	G.tie = Box.tie;
	G.innings = Box.innings;
	return Reporter.Preview(*Uni, G, Events);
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

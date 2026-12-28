#include "KbuSession.h"

#include "Scalability.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "KbuCoreSubsystem.h"
#include "KbuOdds.h"
#include "KbuResolution.h"
#include "Misc/Paths.h"

using namespace kbu::match;

DEFINE_LOG_CATEGORY_STATIC(LogKbuSession, Log, All);

void UKbuSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UKbuCoreSubsystem>();
	Super::Initialize(Collection);
	LoadConfig();
}

void UKbuSession::Deinitialize()
{
	Hands.Reset();
	Clip.Reset();
	Playing.Reset(); // 유니버스 팩을 참조하므로 구단보다 먼저
	Club.Reset();
	Super::Deinitialize();
}

TSharedPtr<FKbuCoreData> UKbuSession::Data() const
{
	return GetGameInstance()->GetSubsystem<UKbuCoreSubsystem>()->Data();
}

void UKbuSession::Go(EKbuScreen Next)
{
	Now = Next;
	Touch();
}

ControlConfig UKbuSession::Control() const
{
	ControlConfig C;
	C.pitching[0] = bPitch;
	C.batting[0] = bBat;
	C.tactics[0] = bTactics;
	C.running[0] = bRunning;
	C.clutchOnly = bClutchOnly;
	return C;
}

FKbuPlaySettings UKbuSession::PlaySettings() const
{
	constexpr double Slow[] = {1.0, 1.5, 2.0};
	FKbuPlaySettings S;
	S.Pitch = static_cast<EKbuPitchKind>(FMath::Clamp(PitchKind, 0, 3));
	S.Bat = static_cast<EKbuBatKind>(FMath::Clamp(BatKind, 0, 2));
	S.Slow = Slow[FMath::Clamp(SlowIndex, 0, 2)];
	S.LatencyMs = FMath::Clamp(LatencyMs, 0, 300);
	S.Ease = FMath::Clamp(Ease, 0.25, 2.0);
	return S;
}

void UKbuSession::SettingsChanged()
{
	SaveConfig();
	if (Hands)
	{
		Hands->Settings = PlaySettings();
	}
	if (Playing && Human() && !Drill)
	{
		bMine = bMine || !bClutchOnly;
		GiveControl();
	}
	if (Club)
	{
		Club->Live = static_cast<EKbuLive>(FMath::Clamp(LiveMode, 0, 2));
		if (!Club->Advancing())
		{
			Club->MyControl = Control();
		}
	}
	Touch();
}

void UKbuSession::Enter(TSharedRef<FKbuMatch> Next, int32 InSide)
{
	Playing = Next;
	Side = InSide;
	Hands = Human() ? MakeShared<FKbuInput>(Next, PlaySettings()) : TSharedPtr<FKbuInput>();
	bSkip = false;
	bHold = false;
	bIntro = false;
	bClutch = bPass = bLook = false;
	bMine = true;
	PlateSeq = 0;
	SeenHalf = -1;
	Seen = 0;
	if (Hands && !Drill)
	{
		Hands->Gate = [this](const DecisionRequest& R) { return AtPlate(R); };
	}
	Speed = 1.0f;
	Go(EKbuScreen::Game);
}

void UKbuSession::GiveControl()
{
	ControlConfig C = Playing->Game().Control();
	C.pitching[Side] = bPitch && bMine;
	C.batting[Side] = bBat && bMine;
	C.tactics[Side] = bTactics && bMine;
	C.running[Side] = bRunning && bMine;
	C.clutchOnly = false; // 승부처는 타석이 시작될 때 화면이 가린다 (AtPlate)
	Playing->Game().SetControl(C);
}

// 한 이닝 안에서 승부처가 이어지면 다시 묻지 않는다. 접전 → 득점권 → 만루로 커질 때만 새로 묻는다
bool UKbuSession::AtPlate(const DecisionRequest& R)
{
	if (bClutch || R.seq == PlateSeq)
	{
		return bClutch;
	}
	PlateSeq = R.seq;
	if (!bClutchOnly)
	{
		bPass = false;
		if (!bMine)
		{
			bMine = true;
			GiveControl();
		}
		return false;
	}
	const int32 Level = KbuClutchLevel(R.state);
	if (R.state.halfIndex != SeenHalf || Level == 0)
	{
		SeenHalf = R.state.halfIndex;
		Seen = 0;
	}
	if (Level > Seen && (R.state.BattingTeam() == Side ? bBat : bPitch))
	{
		Seen = Level;
		Moment = R.state;
		bClutch = true;
		bPass = bLook = false;
		Speed = 1.0f;
		++Clutches;
		Touch();
		return true;
	}
	const bool bWas = bPass;
	bMine = Seen > 0 && Choice == EKbuClutch::Play;
	bPass = !bMine && !bLook && (Seen > 0 ? Choice == EKbuClutch::Skip : !bClutchWatch);
	GiveControl();
	if (bPass != bWas)
	{
		PassWait = 0.0;
		Touch();
	}
	return false;
}

void UKbuSession::Answer(EKbuClutch How, const TOptional<TacticOrder>& Order)
{
	if (!AtClutch())
	{
		return;
	}
	Choice = How;
	bClutch = false;
	bMine = How == EKbuClutch::Play;
	bPass = How == EKbuClutch::Skip;
	PassWait = 0.0;
	GiveControl();
	if (Order)
	{
		ControlConfig C = Playing->Game().Control();
		C.tactics[Side] = true; // 작전을 AI 에게 맡겨 두었어도 이 교체는 한다
		Playing->Game().SetControl(C);
		Playing->Game().QueueOrder(*Order);
	}
	Touch();
}

void UKbuSession::WatchOn(bool bOn)
{
	bLook = bOn;
	bPass = !bOn && AiTurn();
	bSkip = false;
	PassWait = 0.0;
	Touch();
}

bool UKbuSession::StartFriendly(kbu::TeamId Away, kbu::TeamId Home, int32 InSide, uint64 Seed)
{
	const TSharedPtr<FKbuCoreData> Core = Data();
	if (!Core || Away == Home || Away.value >= Core->Pack.teams.size() || Home.value >= Core->Pack.teams.size())
	{
		Message = TEXT("경기를 시작할 수 없습니다 (데이터 팩 또는 팀 선택)");
		Touch();
		return false;
	}
	GameSetup Setup;
	Setup.seed = Seed;
	Setup.away.team = Away;
	Setup.home.team = Home;
	ControlConfig C;
	if (InSide < 2)
	{
		C.pitching[InSide] = bPitch;
		C.batting[InSide] = bBat;
		C.tactics[InSide] = bTactics;
		C.running[InSide] = bRunning;
		C.clutchOnly = bClutchOnly;
		C.pace = true;
	}
	const TSharedRef<FKbuMatch> Next = MakeShared<FKbuMatch>(Core.ToSharedRef());
	if (!Next->Start(Setup, C, Message))
	{
		Touch();
		return false;
	}
	UE_LOG(LogKbuSession, Display, TEXT("경기 시작: %s vs %s, 시드 %llu"), *KbuToFString(Core->Pack.GetTeam(Away).nameKo),
		*KbuToFString(Core->Pack.GetTeam(Home).nameKo), Seed);
	bLive = false;
	Message.Reset();
	bNight = FriendlyTime != 0;
	Enter(Next, InSide);
	bIntro = bShowIntro;
	return true;
}

bool UKbuSession::StartClubMatch(TSharedRef<FKbuMatch> Next, int32 InSide, const GameSetup* Setup, TFunction<void(FKbuMatch&)> Leave)
{
	if (Setup)
	{
		ControlConfig C;
		if (InSide < 2)
		{
			C.pitching[InSide] = bPitch;
			C.batting[InSide] = bBat;
			C.tactics[InSide] = bTactics;
			C.running[InSide] = bRunning;
			C.clutchOnly = bClutchOnly;
			C.pace = true;
		}
		if (!Next->Start(*Setup, C, Message))
		{
			Touch();
			return false;
		}
	}
	bLive = false;
	Message.Reset();
	bNight = FriendlyTime != 0;
	Enter(Next, Setup ? InSide : 2);
	bIntro = Setup && bShowIntro;
	ClubLeave = MoveTemp(Leave);
	return true;
}

void UKbuSession::EndIntro()
{
	bIntro = false;
	Touch();
}

bool UKbuSession::NextDrill(FString& OutError)
{
	const TSharedPtr<FKbuCoreData> Core = Data();
	const TSharedRef<FKbuMatch> Next = MakeShared<FKbuMatch>(Core.ToSharedRef());
	if (!Next->Start(Drill->Setup(*Core, FPlatformTime::Cycles64() % 1000000 + 1), Drill->Control(), OutError))
	{
		return false;
	}
	const float Keep = Playing ? Speed : 1.0f;
	DrillWait = 0.0;
	++DrillRound;
	bNight = FriendlyTime != 0;
	bLive = false;
	Clip.Reset();
	Enter(Next, Drill->Side());
	Speed = Keep;
	return true;
}

bool UKbuSession::StartPractice(const FKbuPractice& Plan)
{
	Message = !Data() || Plan.Mine == Plan.Rival ? TEXT("서로 다른 두 팀을 고르세요") : TEXT("");
	DrillScore = FKbuPracticeScore();
	DrillSkill = FKbuSkill();
	DrillRound = 0;
	Drill = Plan;
	if (!Message.IsEmpty() || !NextDrill(Message))
	{
		Drill.Reset();
		Touch();
		return false;
	}
	return true;
}

FKbuPracticeScore UKbuSession::PracticeScore() const
{
	FKbuPracticeScore Out = DrillScore;
	if (Playing && Drill)
	{
		Out.Add(Drill->Count(*Playing));
	}
	return Out;
}

FKbuSkill UKbuSession::PracticeSkill() const
{
	FKbuSkill Out = DrillSkill;
	if (Hands)
	{
		Out.Add(Hands->Skill());
	}
	return Out;
}

void UKbuSession::ResetPractice()
{
	if (Drill && NextDrill(Message)) // 새 묶음부터 다시 센다
	{
		DrillScore = FKbuPracticeScore();
		DrillSkill = FKbuSkill();
	}
}

FString UKbuSession::SaveDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Franchise"));
}

TArray<FString> UKbuSession::SaveFiles() const
{
	TArray<FString> Out;
	IFileManager::Get().FindFiles(Out, *(SaveDirectory() / TEXT("*.kbu")), true, false);
	Out.Sort();
	return Out;
}

bool UKbuSession::NewFranchise(kbu::TeamId Team, uint64 Seed)
{
	const TSharedPtr<FKbuCoreData> Core = Data();
	if (!Core)
	{
		return false;
	}
	// 같은 구단의 예전 저장은 그대로 두고 빈 번호를 쓴다
	const FString Name = KbuToFString(Core->Pack.GetTeam(Team).shortName);
	FString File;
	for (int32 I = 1; File.IsEmpty() || FPaths::FileExists(File); ++I)
	{
		File = SaveDirectory() / FString::Printf(TEXT("%s_%d.kbu"), *Name, I);
	}
	Club = FKbuFranchise::Create(Core.ToSharedRef(), Team, Seed, File, Message);
	if (Club)
	{
		Message.Reset();
		SettingsChanged();
		Go(EKbuScreen::Franchise);
	}
	Touch();
	return Club.IsValid();
}

bool UKbuSession::OpenFranchise(const FString& File)
{
	const TSharedPtr<FKbuCoreData> Core = Data();
	Club = Core ? FKbuFranchise::Open(Core.ToSharedRef(), SaveDirectory() / File, Message) : nullptr;
	if (Club)
	{
		Message.Reset();
		SettingsChanged();
		Go(EKbuScreen::Franchise);
	}
	Touch();
	return Club.IsValid();
}

void UKbuSession::CloseFranchise()
{
	if (Club && Club->Save(Message))
	{
		Club.Reset();
		Go(EKbuScreen::Title);
	}
	Touch();
}

void UKbuSession::Advance(EKbuAdvance Mode)
{
	if (Club && !Club->Advancing())
	{
		Club->MyControl = Control();
		const auto& Games = Club->World().State().games;
		LastGame = kbu::GameId();
		for (const auto& G : Games)
		{
			LastGame = G.home == Club->Team() || G.away == Club->Team() ? G.id : LastGame;
		}
		bWasAdvancing = Club->Advance(Mode);
		Touch();
	}
}

bool UKbuSession::NightOn(const kbu::calendar::Date& Day) // KBO: 주말은 낮, 평일은 밤 경기로 본다
{
	const auto Week = Day.GetWeekday();
	return Week != kbu::calendar::Weekday::Sat && Week != kbu::calendar::Weekday::Sun;
}

bool UKbuSession::OpenPast(kbu::GameId Id)
{
	const TSharedPtr<FKbuCoreData> Core = Data();
	if (!Core || !Club || Club->Advancing() || Playing)
	{
		return false;
	}
	const auto& Games = Club->World().State().games;
	const auto It = std::find_if(Games.begin(), Games.end(), [Id](const auto& G) { return G.id == Id; });
	Message = TEXT("이 경기의 자세한 기록이 남아 있지 않습니다");
	if (It != Games.end() && !It->eventBlob.empty())
	{
		auto Events = Club->World().GameEvents(*It);
		const TSharedRef<FKbuMatch> Next = MakeShared<FKbuMatch>(Core.ToSharedRef(), &Club->World().Pack());
		if (Events && Next->Open(std::move(Events).Value(), It->date.Month(), Message))
		{
			Message.Reset();
			bLive = false;
			bNight = NightOn(It->date);
			PastDay = KbuToFString(It->date.ToString());
			PastGame = Id;
			Enter(Next, 2);
			return true;
		}
	}
	Touch();
	return false;
}

void UKbuSession::DelegateRest()
{
	if (Playing)
	{
		Playing->Game().DelegateAll();
		bClutch = bPass = false;
		Speed = 8.0f;
		Touch();
	}
}

void UKbuSession::LeaveMatch()
{
	if (!Playing)
	{
		return;
	}
	const bool bPast = Playing->Recorded();
	bIntro = bClutch = bPass = false;
	if (!Playing->Done() && !bPast)
	{
		Playing->Game().DelegateAll(); // 중간에 나가면 남은 경기는 AI 가 치른다
	}
	Hands.Reset();
	Clip.Reset();
	const bool bClub = static_cast<bool>(ClubLeave);
	if (bClub)
	{
		const TFunction<void(FKbuMatch&)> Leave = MoveTemp(ClubLeave);
		ClubLeave.Reset();
		Leave(*Playing);
	}
	Playing.Reset();
	if (bLive && Club)
	{
		Club->FinishLiveMatch();
	}
	Go(bClub ? EKbuScreen::DiamondClub : bLive || bPast ? EKbuScreen::Franchise : Drill ? EKbuScreen::Practice : EKbuScreen::Title);
	bLive = false;
	Drill.Reset();
}

void UKbuSession::ApplyQuality() const
{
	Scalability::FQualityLevels Levels;
	Levels.SetFromSingleQualityLevel(Quality <= 0 ? 0 : Quality + 1);
	Levels.ResolutionQuality = Quality <= 0 ? 60.0f : Quality == 1 ? 75.0f : 100.0f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Window = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Window);
		Levels.ResolutionQuality = KbuFitPercent(FIntPoint(Window.X, Window.Y), Levels.ResolutionQuality);
	}
	Scalability::SetQualityLevels(Levels);
}

void UKbuSession::PlayClip(uint32 PitchSeq, const FString& Label)
{
	Clip = Playing && PitchSeq > 0 ? Playing->MakeClip(PitchSeq) : nullptr;
	ClipLabel = Label;
	Touch();
}

void UKbuSession::StopClip()
{
	Clip.Reset();
	Touch();
}

void UKbuSession::Tick(double RealSec)
{
	if (Club)
	{
		if (TSharedPtr<FKbuMatch> Next = Club->TakeLiveMatch())
		{
			bLive = true;
			UE_LOG(LogKbuSession, Display, TEXT("우리 경기 시작: %s"), *KbuToFString(Club->World().State().date.ToString()));
			bNight = NightOn(Club->World().State().date);
			const bool bHome = Next->Setup().home.team == Club->Team();
			Enter(Next.ToSharedRef(), Club->Live == EKbuLive::Play ? (bHome ? kHome : kAway) : 2);
			bIntro = bShowIntro;
		}
		if (bWasAdvancing && !Club->Advancing())
		{
			bWasAdvancing = false;
			Touch();
			if (bShowResult)
			{
				bShowResult = false;
				kbu::GameId New;
				for (const auto& G : Club->World().State().games)
				{
					New = G.home == Club->Team() || G.away == Club->Team() ? G.id : New;
				}
				if (New.IsValid() && !(New == LastGame))
				{
					OpenPast(New);
				}
			}
		}
	}
	if (Introducing()) // 시간은 멈춘 채 선발 명단까지만 받는다
	{
		const std::size_t Before = Playing->Replay().ShownEvents().size();
		Playing->Tick(0.0);
		if (Playing->Replay().ShownEvents().size() != Before)
		{
			Touch();
		}
		return;
	}
	if (!Playing || bHold || bClutch)
	{
		return;
	}
	if (Clip) // 경기는 멈춰 두고 다시보기만 돌린다
	{
		Clip->Advance(RealSec * 0.8);
		if (Clip->CaughtUp())
		{
			StopClip();
		}
		return;
	}
	if (Drill && Drill->Over(*Playing))
	{
		DrillWait += RealSec;
		if (DrillWait > 1.2) // 결과를 보고 나서 다시 시작
		{
			DrillScore = PracticeScore();
			DrillSkill = PracticeSkill();
			NextDrill(Message);
			return;
		}
	}
	const bool bPaused = Hands && Hands->Paused();
	if (Passing() && !bSkip) // 한 타석씩 결과를 보여 주며 넘긴다
	{
		PassWait += RealSec;
		if (PassWait < 0.55)
		{
			return;
		}
		PassWait = 0.0;
		bSkip = true;
	}
	auto Asking = [this] { return bClutch || (Hands && (!Hands->Prompt().Title.IsEmpty() || !Hands->Prompt().Options.IsEmpty())); };
	if (bSkip && !Asking()) // 다음 타석까지: 장면을 빨리 돌려 같은 순서로 끝까지 보여 준다
	{
		const std::size_t Before = Playing->Replay().ShownEvents().size();
		for (int32 I = 0; I < 240 && bSkip; ++I)
		{
			Playing->Tick(0.25);
			if (Hands)
			{
				Hands->Tick(0.0);
			}
			const auto& Log = Playing->Replay().ShownEvents();
			bSkip = !Asking() && !Playing->Done() &&
				std::none_of(Log.begin() + static_cast<std::ptrdiff_t>(Before), Log.end(), [](const GameEvent& E) { return E.type == EventType::PlateAppearanceEnd; });
		}
		if (bPass && !bSkip)
		{
			Touch();
		}
		return;
	}
	bSkip = false;
	const double Rate = Hands && Asking() ? Hands->TimeScale() : FMath::Clamp(Speed, 0.1f, 100.0f);
	Playing->Tick(bPaused && !Asking() ? 0.0 : RealSec * Rate);
	if (Hands)
	{
		Hands->Tick(RealSec);
	}
}

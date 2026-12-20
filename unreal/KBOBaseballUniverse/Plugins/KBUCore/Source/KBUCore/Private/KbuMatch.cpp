#include "KbuMatch.h"

#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"

FString FKbuCoreData::FindPackDirectory()
{
	for (const FString& Dir : {FPaths::ProjectDir() / TEXT("../../data/packs/kbo_2026"),
			 FString(FPlatformProcess::BaseDir()) / TEXT("KbuData/kbo_2026")})
	{
		const FString Full = FPaths::ConvertRelativePathToFull(Dir);
		if (FPaths::FileExists(Full / TEXT("manifest.json")))
		{
			return Full;
		}
	}
	return FString();
}

TSharedPtr<FKbuCoreData> FKbuCoreData::Load(const FString& Directory, FString& OutError)
{
	auto Pack = kbu::data::LoadPack(std::filesystem::path(*Directory));
	if (!Pack)
	{
		OutError = KbuToFString(Pack.GetError().message);
		return nullptr;
	}
	TSharedPtr<FKbuCoreData> Out = MakeShared<FKbuCoreData>();
	Out->Pack = std::move(Pack).Value();
	auto Rules = kbu::rules::ResolveRuleSet(Out->Pack, "KBO_2026");
	auto Params = kbu::match::LoadModelParams(Out->Pack);
	if (!Rules || !Params)
	{
		OutError = KbuToFString(!Rules ? Rules.GetError().message : Params.GetError().message);
		return nullptr;
	}
	Out->Rules = std::move(Rules).Value();
	Out->Params = Params.Value();
	Out->Model = MakeUnique<kbu::match::StatisticalModel>(Out->Pack, Out->Params);
	return Out;
}

FKbuMatch::FKbuMatch(TSharedRef<FKbuCoreData> InData, const kbu::data::LoadedPack* InPack)
	: CoreData(InData), GamePack(InPack ? *InPack : InData->Pack), Core(GamePack, *InData->Rules, *InData->Model, InData->Params), Player(GamePack)
{
}

FKbuMatch::FKbuMatch(TSharedRef<FKbuCoreData> InData, kbu::data::LoadedPack&& OwnedPack, const kbu::rules::RuleSet* InRules)
	: CoreData(InData)
	, OwnPack(MakeUnique<kbu::data::LoadedPack>(std::move(OwnedPack)))
	, OwnRules(InRules ? std::optional<kbu::rules::RuleSet>(*InRules) : std::nullopt)
	, GamePack(*OwnPack)
	, OwnModel(MakeUnique<kbu::match::StatisticalModel>(*OwnPack, InData->Params))
	, Core(GamePack, OwnRules ? *OwnRules : *InData->Rules, *OwnModel, InData->Params)
	, Player(GamePack)
{
}

bool FKbuMatch::Start(const kbu::match::GameSetup& Setup, const kbu::match::ControlConfig& Control, FString& OutError,
	kbu::match::IEventSink* ExtraSink)
{
	Core.EnablePlayScripts(true);
	const auto Status = Core.Start(Setup, Control, ExtraSink);
	if (!Status)
	{
		OutError = KbuToFString(Status.GetError().message);
		return false;
	}
	return true;
}

bool FKbuMatch::Open(std::vector<kbu::match::GameEvent> InEvents, int32 Month, FString& OutError)
{
	using namespace kbu::match;
	if (InEvents.empty() || InEvents.front().type != EventType::GameStart)
	{
		OutError = TEXT("이 경기의 자세한 기록이 남아 있지 않습니다");
		return false;
	}
	const auto& Info = std::get<GameStartData>(InEvents.front().data);
	GameSetup S;
	S.away.team = Info.away;
	S.home.team = Info.home;
	S.seed = Info.seed;
	S.month = Month;
	Record = S;
	AllScripts = RebuildPlayScripts(GamePack, InEvents);
	Player.Append(InEvents, AllScripts, true);
	for (int32 I = 0; I < 1000 && (I == 0 || !Player.CaughtUp()); ++I)
	{
		Player.Advance(100000.0);
	}
	bCoreDone = true;
	return true;
}

void FKbuMatch::Tick(double DeltaSec)
{
	if (Record)
	{
		return; // 이미 끝까지 재생해 두었다
	}
	// 멈췄는지를 먼저 본다: 멈춘 뒤에 꺼낸 이벤트에는 그때까지의 것이 모두 들어 있다
	const bool bFinished = Core.Finished();
	const auto Pending = Core.Pending();
	const bool bStopped = bFinished || Pending.has_value();
	AskedSeq = Pending ? std::optional<uint64>(Pending->seq) : std::nullopt;
	Core.TakeStream(Events, Scripts);
	for (const kbu::match::GameEvent& E : Events)
	{
		NewestPitch = E.type == kbu::match::EventType::PitchThrown ? E.seq : NewestPitch;
	}
	AllScripts.insert(AllScripts.end(), Scripts.begin(), Scripts.end());
	Player.Append(Events, Scripts, bStopped);
	Player.Advance(DeltaSec);
	bCoreDone = bFinished;
}

TSharedPtr<FKbuReplay> FKbuMatch::MakeClip(uint32 PitchSeq) const
{
	using namespace kbu::match;
	const auto& Log = Player.ShownEvents();
	// 그 투구부터 타석이 끝날 때까지
	std::size_t End = 0;
	while (End < Log.size() && (Log[End].seq <= PitchSeq || Log[End].type != EventType::PlateAppearanceEnd))
	{
		++End;
	}
	End = FMath::Min(End + 1, Log.size());
	while (End < Log.size() && (Log[End].type == EventType::RunnerAdvance || Log[End].type == EventType::Run || Log[End].type == EventType::Out || Log[End].type == EventType::FieldingCredit))
	{
		++End;
	}
	if (End == 0)
	{
		return nullptr;
	}
	std::vector<PlayScript> Plays;
	for (const PlayScript& S : AllScripts)
	{
		if (S.anchorSeq <= Log[End - 1].seq)
		{
			Plays.push_back(S);
		}
	}
	TSharedPtr<FKbuReplay> Clip = MakeShared<FKbuReplay>(GamePack);
	Clip->Append(std::vector<GameEvent>(Log.begin(), Log.begin() + static_cast<std::ptrdiff_t>(End)), Plays, true);
	for (int32 I = 0; I < 400000 && Clip->PitchSeq() < PitchSeq && (I == 0 || !Clip->CaughtUp()); ++I)
	{
		Clip->Advance(0.2);
	}
	return Clip->PitchSeq() == PitchSeq ? Clip : nullptr;
}

TArray<FKbuHighlight> FKbuMatch::Highlights() const
{
	using namespace kbu::match;
	TArray<FKbuHighlight> Out;
	uint32 Pitch = 0;
	int32 Outs = 0; // 이 투구 뒤의 아웃 수
	for (const GameEvent& E : Player.ShownEvents())
	{
		if (E.type == EventType::PitchThrown)
		{
			Pitch = E.seq;
			Outs = 0;
		}
		Outs += E.type == EventType::Out ? 1 : 0;
		if (E.type != EventType::PlateAppearanceEnd || Pitch == 0)
		{
			continue;
		}
		const auto& D = std::get<PlateAppearanceEndData>(E.data);
		const bool bStrikeout = D.result == PaResult::Strikeout;
		FString What;
		if (D.result == PaResult::HomeRun)
		{
			What = FString::Printf(TEXT("홈런 (%d타점)"), D.rbi);
		}
		else if (D.rbi > 0)
		{
			What = FString::Printf(TEXT("%d타점"), D.rbi);
		}
		else if (D.groundIntoDoublePlay || (Outs >= 2 && !bStrikeout))
		{
			What = TEXT("병살");
		}
		else if (bStrikeout && E.snap.bases[0].IsValid() && E.snap.bases[1].IsValid() && E.snap.bases[2].IsValid())
		{
			What = TEXT("만루 삼진");
		}
		if (!What.IsEmpty())
		{
			Out.Add({Pitch, FString::Printf(TEXT("%d회%s  %s  %s"), E.snap.inning, E.snap.half == Half::Top ? TEXT("초") : TEXT("말"), *KbuToFString(GamePack.GetPlayer(D.batter).nameKo), *What)});
		}
		Pitch = 0;
	}
	return Out;
}

uint32 FKbuMatch::LastPlayPitch() const
{
	const auto& Log = Player.ShownEvents();
	bool bEnded = false;
	for (auto It = Log.rbegin(); It != Log.rend(); ++It)
	{
		bEnded = bEnded || It->type == kbu::match::EventType::PlateAppearanceEnd;
		if (bEnded && It->type == kbu::match::EventType::PitchThrown)
		{
			return It->seq;
		}
	}
	return 0;
}

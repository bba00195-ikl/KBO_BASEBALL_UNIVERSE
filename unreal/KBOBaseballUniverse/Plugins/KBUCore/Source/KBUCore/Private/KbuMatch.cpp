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

void FKbuMatch::Tick(double DeltaSec)
{
	// 멈췄는지를 먼저 본다: 멈춘 뒤에 꺼낸 이벤트에는 그때까지의 것이 모두 들어 있다
	const bool bFinished = Core.Finished();
	const bool bStopped = bFinished || Core.Pending().has_value();
	Core.TakeStream(Events, Scripts);
	for (const kbu::match::GameEvent& E : Events)
	{
		NewestPitch = E.type == kbu::match::EventType::PitchThrown ? E.seq : NewestPitch;
	}
	Player.Append(Events, Scripts, bStopped);
	Player.Advance(DeltaSec);
	bCoreDone = bFinished;
}
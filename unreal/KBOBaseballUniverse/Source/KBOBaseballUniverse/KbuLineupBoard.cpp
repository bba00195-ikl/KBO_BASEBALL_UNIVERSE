#include "KbuBoard.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "KbuLineupData.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "kbu/universe/news.hpp"

#include <filesystem>

// 실제 구장 전광판의 타순 화면을 따라 그린 것. 양옆 두 팀 타순, 가운데 지금 타자, 아래 투구 띠와 이닝 점수
namespace KbuLineup
{
using namespace kbu::match;
using kbu::PlayerId;
using kbu::domain::Position;

FSlateFontInfo LoadFont(const TCHAR* File, int32 Size, const TCHAR* Fallback = TEXT("Bold"))
{
	static TMap<FString, TSharedPtr<const FCompositeFont>> Kept;
	TSharedPtr<const FCompositeFont>& Font = Kept.FindOrAdd(File);
	if (!Font)
	{
		const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts") / File;
		if (FPaths::FileExists(Path))
		{
			Font = MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
		}
	}
	return Font ? FSlateFontInfo(Font, Size) : FCoreStyle::GetDefaultFontStyle(Fallback, Size);
}

FSlateFontInfo Hangul(int32 Size) { return LoadFont(TEXT("malgunbd.ttf"), Size); }   // 굵은 고딕
FSlateFontInfo Digits(int32 Size) { return LoadFont(TEXT("bahnschrift.ttf"), Size); } // 전광판 숫자 (좌우로 좁혀 쓴다)

// data/ui/board 의 그림. 처음 쓸 때 한 번 읽는다
const FSlateBrush* Art(const FString& File)
{
	static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
	TUniquePtr<FSlateBrush>& Kept = Cache.FindOrAdd(File);
	if (!Kept)
	{
		Kept = MakeUnique<FSlateBrush>();
		Kept->DrawAs = ESlateBrushDrawType::NoDrawType;
		for (const TCHAR* Up : {TEXT("../../ui/board"), TEXT("../ui/board")})
		{
			const FString Path = FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / File);
			FImage Whole;
			if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Whole))
			{
				continue;
			}
			Whole.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Whole))
			{
				Made->AddToRoot();
				Kept->SetResourceObject(Made);
				Kept->ImageSize = FVector2D(Whole.SizeX, Whole.SizeY);
				Kept->DrawAs = ESlateBrushDrawType::Image;
			}
			break;
		}
	}
	return Kept.Get();
}

// 구단 로고 (data/logos, 없으면 nullptr)
const FSlateBrush* Logo(const kbu::data::LoadedPack& Pack, kbu::TeamId T)
{
	static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
	if (!T.IsValid() || T.value >= Pack.teams.size())
	{
		return nullptr;
	}
	const auto& Unit = Pack.GetTeam(T);
	const FString Id = KbuToFString((Unit.parent.IsValid() ? Pack.GetTeam(Unit.parent) : Unit).sourceId).Replace(TEXT("kbo:"), TEXT(""));
	TUniquePtr<FSlateBrush>& Kept = Cache.FindOrAdd(Id);
	if (!Kept)
	{
		Kept = MakeUnique<FSlateBrush>();
		Kept->DrawAs = ESlateBrushDrawType::NoDrawType;
		for (const TCHAR* Up : {TEXT("../../logos/hd"), TEXT("../logos/hd"), TEXT("../../logos"), TEXT("../logos")})
		{
			const FString File = FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / Id + TEXT(".png"));
			FImage Whole;
			if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File, Whole))
			{
				continue;
			}
			Whole.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			if (constexpr int32 Tall = 160; Whole.SizeY > Tall) // 전광판 칸에 맞는 크기로 줄여 둔다
			{
				FImage Less;
				Whole.ResizeTo(Less, FMath::RoundToInt(static_cast<float>(Whole.SizeX) * Tall / Whole.SizeY), Tall, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
				Whole = MoveTemp(Less);
			}
			if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(Whole))
			{
				Made->AddToRoot();
				Kept->SetResourceObject(Made);
				Kept->ImageSize = FVector2D(Whole.SizeX, Whole.SizeY);
				Kept->DrawAs = ESlateBrushDrawType::Image;
			}
			break;
		}
	}
	return Kept->DrawAs == ESlateBrushDrawType::Image ? Kept.Get() : nullptr;
}

// 등번호 (data/ui/board/numbers.json, KBO 선수 페이지에서 모음). 없으면 -1
int32 BackNumber(const std::string& SourceId)
{
	static TMap<FString, int32> Numbers;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		for (const TCHAR* Up : {TEXT("../../ui/board"), TEXT("../ui/board")})
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / TEXT("numbers.json"))))
			{
				continue;
			}
			TSharedPtr<FJsonObject> Root;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root)
			{
				for (const auto& Pair : Root->Values)
				{
					// "0", "02" 는 글자로 적혀 있다
					Numbers.Add(FString(Pair.Key), Pair.Value->Type == EJson::String ? kbu::domain::ParseUniform(TCHAR_TO_UTF8(*Pair.Value->AsString())) : static_cast<int32>(Pair.Value->AsNumber()));
				}
			}
			break;
		}
		// 카드 모드 선수는 카드 id 로 찾는다 (cards/uniform_numbers.json, 과거 선수는 그 시즌 번호)
		FString Cards;
		TSharedPtr<FJsonObject> CardRoot;
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (FFileHelper::LoadFileToString(Cards, *FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / TEXT("cards/uniform_numbers.json"))) &&
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Cards), CardRoot) && CardRoot && CardRoot->TryGetArrayField(TEXT("numbers"), Rows))
		{
			for (const TSharedPtr<FJsonValue>& Row : *Rows)
			{
				FString Card, Text;
				if (Row->AsObject()->TryGetStringField(TEXT("cardId"), Card) && Row->AsObject()->TryGetStringField(TEXT("number"), Text))
				{
					Numbers.Add(Card, kbu::domain::ParseUniform(TCHAR_TO_UTF8(*Text)));
				}
			}
		}
	}
	const int32* Found = Numbers.Find(KbuToFString(SourceId));
	return Found ? *Found : -1;
}

// 2027 KBO 심판위원 (data/ui/board/umpires.json). 경기마다 4명(주심 CH, 1·2·3루심)을 정해 둔다
TArray<FString> Crew(uint32 Game)
{
	static TArray<FString> All;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		for (const TCHAR* Up : {TEXT("../../ui/board"), TEXT("../ui/board")})
		{
			FString Text;
			TSharedPtr<FJsonObject> Root;
			if (FFileHelper::LoadFileToString(Text, *FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / TEXT("umpires.json")))
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root)
			{
				Root->TryGetStringArrayField(TEXT("umpires"), All);
				break;
			}
		}
	}
	TArray<FString> Out;
	if (All.Num() < 4)
	{
		return Out;
	}
	FRandomStream Pick(static_cast<int32>(Game));
	TArray<FString> Left = All;
	for (int32 I = 0; I < 4; ++I)
	{
		Out.Add(Left[Pick.RandHelper(Left.Num())]);
		Left.Remove(Out.Last());
	}
	return Out;
}

// 영문 구단 이름 (전광판 머리)
FString English(const kbu::data::LoadedPack& Pack, kbu::TeamId T)
{
	if (!T.IsValid() || T.value >= Pack.teams.size())
	{
		return FString();
	}
	const auto& Unit = Pack.GetTeam(T);
	const FString Id = KbuToFString((Unit.parent.IsValid() ? Pack.GetTeam(Unit.parent) : Unit).sourceId);
	const TPair<const TCHAR*, const TCHAR*> Names[] = {{TEXT("lotte"), TEXT("LOTTE GIANTS")}, {TEXT("doosan"), TEXT("DOOSAN BEARS")}, {TEXT("lg"), TEXT("LG TWINS")},
		{TEXT("ssg"), TEXT("SSG LANDERS")}, {TEXT("kiwoom"), TEXT("KIWOOM HEROES")}, {TEXT("hanwha"), TEXT("HANWHA EAGLES")}, {TEXT("samsung"), TEXT("SAMSUNG LIONS")},
		{TEXT("kia"), TEXT("KIA TIGERS")}, {TEXT("nc"), TEXT("NC DINOS")}, {TEXT("kt"), TEXT("KT WIZ")}};
	for (const auto& N : Names)
	{
		if (Id.EndsWith(FString(TEXT("_")) + N.Key))
		{
			return N.Value;
		}
	}
	return KbuToFString(Unit.shortName);
}

const TCHAR* PositionKey(Position P)
{
	static const TCHAR* Keys[] = {TEXT("P"), TEXT("C"), TEXT("1B"), TEXT("2B"), TEXT("3B"), TEXT("SS"), TEXT("LF"), TEXT("CF"), TEXT("RF"), TEXT("DH")};
	const int32 I = int32(P) - 1;
	return I >= 0 && I < 10 ? Keys[I] : TEXT("");
}

const TCHAR* PositionWord(Position P)
{
	switch (P)
	{
	case Position::Pitcher: return TEXT("PITCHER");
	case Position::Catcher: return TEXT("CATCHER");
	case Position::LeftField:
	case Position::CenterField:
	case Position::RightField: return TEXT("OUTFIELDER");
	case Position::DesignatedHitter: return TEXT("HITTER");
	default: return TEXT("INFIELDER");
	}
}

// 타석 결과를 전광판 낱말로
FString Outcome(const PlateAppearanceEndData& E)
{
	switch (E.result)
	{
	case PaResult::Single: return TEXT("안타");
	case PaResult::Double: return TEXT("2루타");
	case PaResult::Triple: return TEXT("3루타");
	case PaResult::HomeRun: return TEXT("홈런");
	case PaResult::Walk: return TEXT("볼넷");
	case PaResult::IntentionalWalk: return TEXT("고의4구");
	case PaResult::HitByPitch: return TEXT("사구");
	case PaResult::Strikeout: return TEXT("삼진");
	case PaResult::DoublePlay: return TEXT("병살");
	case PaResult::SacrificeFly: return TEXT("희비");
	case PaResult::SacrificeBunt: return TEXT("희번");
	case PaResult::FieldersChoice: return TEXT("야선");
	case PaResult::ReachedOnError: return TEXT("실책");
	default: break;
	}
	switch (E.battedBall)
	{
	case BattedBallType::GroundBall: return TEXT("땅볼");
	case BattedBallType::LineDrive: return TEXT("직선타");
	case BattedBallType::PopUp: return TEXT("파울플");
	default: return TEXT("뜬공");
	}
}

void FTally::Update(const UKbuSession* Session)
{
	const FKbuReplay* Stage = Session->Stage();
	const void* NewKey = Stage;
	const size_t Count = Stage ? Stage->ShownEvents().size() : 0;
	if (NewKey == Key && Count == Seen)
	{
		return;
	}
	*this = FTally();
	Key = NewKey;
	Seen = Count;
	if (!Stage)
	{
		return;
	}
	int32 Fielding = 1;
	for (const GameEvent& Ev : Stage->ShownEvents())
	{
		const int32 Bat = Ev.snap.half == Half::Top ? 0 : 1;
		Fielding = 1 - Bat;
		if (const auto* L = std::get_if<LineupData>(&Ev.data))
		{
			for (int32 I = 0; I < 9; ++I)
			{
				Order[L->team][I] = L->order[I];
				Spot[L->team][I] = L->positions[I];
			}
			Arm[L->team] = L->pitcher;
		}
		else if (const auto* Sub = std::get_if<SubstitutionData>(&Ev.data))
		{
			if (Sub->battingSlot >= 0 && Sub->battingSlot < 9)
			{
				Order[Sub->team][Sub->battingSlot] = Sub->in;
				Spot[Sub->team][Sub->battingSlot] = Sub->position;
			}
			if (Sub->position == Position::Pitcher && Sub->in != Arm[Sub->team])
			{
				Arm[Sub->team] = Sub->in;
				T[Sub->team] = Balls[Sub->team] = Strikes[Sub->team] = K[Sub->team] = 0;
			}
		}
		else if (const auto* Pitch = std::get_if<PitchThrownData>(&Ev.data))
		{
			if (Pitch->pitcher != Arm[Fielding])
			{
				Arm[Fielding] = Pitch->pitcher;
				T[Fielding] = Balls[Fielding] = Strikes[Fielding] = K[Fielding] = 0;
			}
			LastThrower = Pitch->pitcher;
			Decision = INDEX_NONE;
			++T[Fielding];
			++Pitches;
			Kmh = Pitch->speedKmh;
		}
		else if (const auto* Call = std::get_if<PitchResultData>(&Ev.data))
		{
			(Call->call == PitchCall::Ball || Call->call == PitchCall::HitByPitch ? Balls : Strikes)[Fielding]++;
		}
		else if (const auto* End = std::get_if<PlateAppearanceEndData>(&Ev.data))
		{
			Decision = IsHit(End->result) ? 0 : End->result == PaResult::ReachedOnError ? 1 : End->result == PaResult::FieldersChoice ? 2 : INDEX_NONE;
			H[Bat] += IsHit(End->result) ? 1 : 0;
			B[Bat] += End->result == PaResult::Walk || End->result == PaResult::IntentionalWalk ? 1 : 0;
			E[Fielding] += End->result == PaResult::ReachedOnError ? 1 : 0;
			K[Fielding] += End->result == PaResult::Strikeout ? 1 : 0;
			Today.FindOrAdd(End->batter.value).Add(Outcome(*End));
			for (int32 I = 0; I < 9; ++I)
			{
				Next[Bat] = Order[Bat][I] == End->batter ? (I + 1) % 9 : Next[Bat];
			}
		}
		// 공수 교대 직전, 베이스를 비우기 전에 기록한 잔루다.
		if (Ev.type == EventType::InningEnd)
		{
			for (const auto Runner : Ev.snap.bases)
				if (Runner.IsValid()) ++LOB[Bat];
		}
		if (Ev.type == EventType::Run && Ev.snap.inning >= 1)
		{
			if (Runs[Bat].Num() < Ev.snap.inning)
			{
				Runs[Bat].SetNumZeroed(Ev.snap.inning);
			}
			Runs[Bat][Ev.snap.inning - 1]++;
			LastColumn[Bat] += Ev.snap.inning >= 12 ? 1 : 0;
			R[Bat]++;
		}
	}
}

// 올 시즌 기록. 구단 운영 중이면 게임 안 시즌, 아니면(또는 아직 없으면) 가장 최근 실제 시즌
kbu::universe::CareerLine Season(UKbuSession* Session, PlayerId Id, bool bPitching)
{
	kbu::universe::CareerLine Out;
	if (!Id.IsValid())
	{
		return Out;
	}
	if (const auto Club = Session->Franchise())
	{
		if (const auto* R = Club->Report().Find(Id); R && (bPitching ? R->pit.bf > 0 : R->bat.pa > 0))
		{
			Out.bat = R->bat;
			Out.pit = R->pit;
			return Out;
		}
	}
	static TOptional<kbu::universe::RealSeasons> Years;
	if (!Years && Session->Data())
	{
		Years.Emplace();
		for (const TCHAR* Up : {TEXT("../../records/kbo_years.json"), TEXT("../records/kbo_years.json")})
		{
			const FString Path = FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up);
			if (FPaths::FileExists(Path))
			{
				if (auto Real = kbu::universe::LoadRealSeasons(std::filesystem::path(*Path), Session->Data()->Pack))
				{
					Years = std::move(Real).Value();
				}
				break;
			}
		}
	}
	if (Years)
	{
		const auto Lines = Years->Of(Id, bPitching);
		if (!Lines.empty())
		{
			return Lines.back().line;
		}
	}
	return Out;
}

FString Rate(double V) // .286
{
	FString S = FString::Printf(TEXT("%.3f"), V);
	return S.StartsWith(TEXT("0")) ? S.Mid(1) : S;
}
} // namespace

TSharedRef<SWidget> MakeKbuLineupBoard(UKbuSession* Session, const FKbuBoardLook& Look)
{
	using namespace KbuLineup;
	const TSharedRef<FTally> Tally = MakeShared<FTally>();
	auto Now = [Session, Tally]() -> const FTally&
	{
		Tally->Update(Session);
		return *Tally;
	};
	auto Board = [Session] { return Session->Stage() ? Session->Stage()->Board() : FKbuBoard(); };
	auto TeamOf = [Session](int32 Team) -> kbu::TeamId
	{
		const auto Match = Session->Match();
		if (!Match)
		{
			return kbu::TeamId();
		}
		const auto Setup = Match->Setup();
		return Team == 0 ? Setup.away.team : Setup.home.team;
	};
	auto Person = [Session](PlayerId Id) { return Session->Match() && Id.IsValid() ? KbuToFString(Session->Match()->Pack().GetPlayer(Id).nameKo) : FString(); };

	// 둥근 테두리 붓. 화면보다 오래 살아야 해서 공유 포인터로 붙잡아 둔다
	struct FBrushes
	{
		FSlateRoundedBoxBrush Mark, Arm, Row, Pitch, Panel, Box, Tab, None, Line;
		FBrushes(const FKbuBoardLook& L)
			: Mark(FLinearColor::Transparent, 10.0f, L.Mark, 3.0f), Arm(FLinearColor::Transparent, 10.0f, L.ArmMark, 3.0f), Row(L.RowOn, 2.0f), Pitch(L.PitchBack, 4.0f), Panel(L.Panel, 6.0f, L.PanelLine, 2.0f),
			  Box(L.StatBox, 8.0f, FLinearColor(0.75f, 0.78f, 0.82f, 0.9f), 2.0f), Tab(L.StatTab, 4.0f),
			  None(FLinearColor::Transparent, 0.0f), Line(FLinearColor::Transparent, 0.0f, FLinearColor(0.85f, 0.88f, 0.92f, 0.8f), 3.0f)
		{
		}
	};
	const TSharedRef<FBrushes> Brush = MakeShared<FBrushes>(Look);
	const float RightShare = Look.SideRight > 0.0f ? Look.SideRight : Look.Side;
	const float SumOfWidths = Look.Side + Look.Middle + RightShare;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

	auto Text = [](TFunction<FString()> Get, const FSlateFontInfo& Font, const FLinearColor& Color, ETextJustify::Type Justify = ETextJustify::Center) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock).Text_Lambda([Get = MoveTemp(Get)] { return FText::FromString(Get()); }).Font(Font).ColorAndOpacity(Color).Justification(Justify);
	};
	// 세로로 긴 전광판 숫자: 글꼴을 좌우로 좁힌다
	auto Num = [](TFunction<FString()> Get, int32 Size, const FLinearColor& Color, float Pivot = 0.5f) -> TSharedRef<SWidget>
	{
		TSharedRef<STextBlock> Out = SNew(STextBlock).Text_Lambda([Get = MoveTemp(Get)] { return FText::FromString(Get()); }).Font(Digits(Size)).ColorAndOpacity(Color)
			.Justification(Pivot < 0.25f ? ETextJustify::Left : Pivot > 0.75f ? ETextJustify::Right : ETextJustify::Center);
		Out->SetRenderTransform(FSlateRenderTransform(FScale2D(0.74f, 1.0f)));
		Out->SetRenderTransformPivot(FVector2D(Pivot, 0.5f));
		return Out;
	};
	// 글자 사이를 벌려 칸 너비를 채운 이름 (실제 전광판처럼 세 글자 이름도 네 글자 너비)
	auto Spread = [](TFunction<FString()> Get, int32 Size, const FLinearColor& Color) -> TSharedRef<SWidget>
	{
		const TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		for (int32 I = 0; I < 5; ++I)
		{
			Out->AddSlot().FillWidth(TAttribute<float>::CreateLambda([Get, I] { const int32 N = FMath::Max(Get().Len(), 1); return I < N ? 1.0f : 0.0f; }))
				.HAlign(HAlign_Center)[SNew(STextBlock).Font(Hangul(Size)).ColorAndOpacity(Color).Text_Lambda([Get, I] {
					const FString S = Get();
					return FText::FromString(I < S.Len() ? S.Mid(I, 1) : FString());
				})];
		}
		return Out;
	};

	// 한 팀 타순 칸
	auto Lineup = [&](int32 Fixed, float Share) -> TSharedRef<SWidget>
	{
		const bool bThin = (900.0f * Look.Aspect - 20.0f) * Share / SumOfWidths < 360.0f; // 좁은 칸은 글자를 줄인다
		auto Club = [Board, Fixed] { return Fixed < 0 ? Board().BattingTeam() : Fixed; }; // -1: 지금 공격하는 팀
		const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		Rows->AddSlot().AutoHeight().Padding(10, 6, 14, 2)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(64.0f).HeightOverride(52.0f)[SNew(SImage)
				.Image_Lambda([Session, TeamOf, Club] { return Session->Match() ? Logo(Session->Match()->Pack(), TeamOf(Club())) : nullptr; })]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text([Session, TeamOf, Club] { return Session->Match() ? English(Session->Match()->Pack(), TeamOf(Club())) : FString(); }, Hangul(bThin ? 20 : 26), Look.Head, ETextJustify::Center)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Text([Stat = Look.Stat] { return FString(Stat); }, Hangul(17), Look.Head)]]];
		for (int32 I = 0; I <= 9; ++I)
		{
			const bool bArm = I == 9;
			auto Who = [Now, Club, I, bArm] { const int32 Team = Club(); const FTally& T = Now(); return bArm ? T.Arm[Team] : T.Order[Team][I]; };
			auto Outline = [Now, Board, Club, I, bArm, Brush, bRow = Look.RowOn.A > 0.0f]() -> const FSlateBrush*
			{
				const int32 Team = Club();
				const FKbuBoard B = Board();
				const FTally& T = Now();
				if (bArm)
				{
					return B.BattingTeam() != Team && T.Arm[Team].IsValid() ? &Brush->Arm : &Brush->None;
				}
				if (B.BattingTeam() == Team) // 지금 타자는 노란 테두리, 수비 팀의 다음 타자는 하늘색
				{
					return T.Order[Team][I] == B.Batter && B.Batter.IsValid() ? (bRow ? &Brush->Row : &Brush->Arm) : &Brush->None;
				}
				return T.Next[Team] == I && T.Order[Team][I].IsValid() ? &Brush->Mark : &Brush->None;
			};
			auto Spot = [Now, Club, I, bArm] { return bArm ? Position::Pitcher : Now().Spot[Club()][I]; };
			auto Value = [Session, Who, bArm, Stat = Look.Stat]
			{
				const PlayerId Id = Who();
				if (!Id.IsValid())
				{
					return FString();
				}
				const auto L = Season(Session, Id, bArm);
				if (bArm)
				{
					return L.pit.outs > 0 ? FString::Printf(TEXT("%.2f"), L.pit.Era()) : FString(TEXT("-"));
				}
				if (L.bat.pa <= 0)
				{
					return FString(TEXT("-"));
				}
				return Rate(FCString::Strcmp(Stat, TEXT("OPS")) == 0 ? L.bat.Ops() : L.bat.Avg());
			};
			Rows->AddSlot().FillHeight(1.0f).Padding(6, 1)[SNew(SBorder).BorderImage_Lambda(Outline).Padding(FMargin(8, 0))[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(bThin ? 26.0f : 34.0f)[Num([I, bArm] { return bArm ? FString() : FString::FromInt(I + 1); }, bThin ? 32 : 40, Look.Ink)]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).MaxWidth(250.0f).VAlign(VAlign_Center).Padding(4, 0, bThin ? 4 : 10, 0)[Spread([Person, Who] { return Person(Who()); }, bThin ? 25 : 32, Look.Ink)]
				+ SHorizontalBox::Slot().FillWidth(0.001f)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(bThin ? 42.0f : 52.0f)[SNew(STextBlock).Font(LoadFont(TEXT("bahnschrift.ttf"), bThin ? 21 : 26)).Justification(ETextJustify::Center)
					.Text_Lambda([Spot] { return FText::FromString(PositionKey(Spot())); })
					.ColorAndOpacity_Lambda([Spot, Gold = Look.Gold, Pink = Look.Pink, Sky = Look.Sky] { const Position P = Spot(); return FSlateColor(P == Position::Pitcher ? Gold : P == Position::DesignatedHitter ? Pink : Sky); })]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(bThin ? 78.0f : 100.0f)[Num(Value, bThin ? 30 : 38, Look.Ink, 1.0f)]]]];
		}
		return SNew(SBorder).BorderImage(&Brush->Panel).Padding(FMargin(0, 0, 0, 8))[Rows];
	};

	// 가운데: 지금 타자
	// 가운데 칸 너비 (좁은 전광판은 이름 글자와 기록 칸을 줄인다)
	const float CardWidth = (900.0f * Look.Aspect - 20.0f) * Look.Middle / SumOfWidths - 16.0f;
	const float StatWidth = FMath::Min(500.0f, CardWidth * 0.5f);
	auto Label = [&](const TCHAR* S) -> TSharedRef<SWidget> { return Text([S] { return FString(S); }, Hangul(StatWidth < 460.0f ? 17 : 22), Look.Label); };
	auto Batter = [Board] { return Board().Batter; };
	auto Bats = [Session, Batter] { return Season(Session, Batter(), false).bat; };
	auto Cell = [&](const TCHAR* Head, TFunction<FString()> Get) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(Head)]
			+ SVerticalBox::Slot().AutoHeight()[Num(MoveTemp(Get), StatWidth < 460.0f ? 34 : 40, Look.Ink)];
	};
	const FSlateBrush* Back = Look.Art ? Art(FString(Look.Art).Replace(TEXT(".jpg"), TEXT("_bare.jpg"))) : nullptr; // 사람이 없는 배경
	auto Source = [Session](PlayerId Id) { return Session->Match() && Id.IsValid() ? Session->Match()->Pack().GetPlayer(Id).sourceId : std::string(); };
	const FLinearColor NameInk = Look.CardInk.A > 0.0f ? Look.CardInk : Look.Ink;
	const int32 NameSize = CardWidth < 900.0f ? 64 : 84;
	auto BattingClub = [TeamOf, Board] { return TeamOf(Board().BattingTeam()); };
	const TSharedRef<SWidget> Card = SNew(SBorder).BorderImage(White).BorderBackgroundColor(Look.CardBack).Padding(0).Clipping(EWidgetClipping::ClipToBounds)[SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(Back)]]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 14, 28, 0)[SNew(SBox).WidthOverride(150.0f).HeightOverride(96.0f)[SNew(SImage)
			.Image_Lambda([Session, BattingClub] { return Session->Match() ? Logo(Session->Match()->Pack(), BattingClub()) : nullptr; })]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(34, 0, 0, 22)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, -40)[SNew(SBox).RenderTransform(FSlateRenderTransform(FShear2D(-0.22f, 0.0f)))[Num([Now, Board, Source]
				{
					const FKbuBoard B = Board();
					if (const int32 No = BackNumber(Source(B.Batter)); No >= 0) // 등번호, 모르면 타순
					{
						return KbuUniform(No);
					}
					const FTally& T = Now();
					for (int32 I = 0; I < 9; ++I)
					{
						if (T.Order[B.BattingTeam()][I] == B.Batter && B.Batter.IsValid())
						{
							return FString::FromInt(I + 1);
						}
					}
					return FString();
				}, 110, Look.Number, 0.0f)]]
			+ SVerticalBox::Slot().AutoHeight()[Text([Person, Batter] { return Person(Batter()); }, Hangul(NameSize), NameInk, ETextJustify::Left)]
			+ SVerticalBox::Slot().AutoHeight().Padding(6, -10, 0, 0)[SNew(SBox).RenderTransform(FSlateRenderTransform(FShear2D(-0.2f, 0.0f)))[Text([Now, Board]
				{
					const FKbuBoard B = Board();
					const FTally& T = Now();
					for (int32 I = 0; I < 9; ++I)
					{
						if (T.Order[B.BattingTeam()][I] == B.Batter && B.Batter.IsValid())
						{
							return FString(PositionWord(T.Spot[B.BattingTeam()][I]));
						}
					}
					return FString();
				}, LoadFont(TEXT("bahnschrift.ttf"), 24), NameInk, ETextJustify::Left)]]]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0, 0, 26, 26)[SNew(SBox).WidthOverride(StatWidth)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(18, 0, 0, -4)[SNew(SBorder).BorderImage(&Brush->Tab).Padding(FMargin(26, 3))[Text([] { return FString(TEXT("오 늘 의 기 록")); }, Hangul(19), Look.Ink)]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(&Brush->Box).Padding(FMargin(26, 14)).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(52.0f).VAlign(VAlign_Center)[Text([Now, Batter]
				{
					const TArray<FString>* Done = Now().Today.Find(Batter().value);
					return Done && Done->Num() > 0 ? FString::Join(*Done, TEXT("    ")) : FString(TEXT("첫 타석"));
				}, Hangul(30), Look.Ink, ETextJustify::Left)]]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(18, 16, 0, -4)[SNew(SBorder).BorderImage(&Brush->Tab).Padding(FMargin(26, 3))[Text([] { return FString(TEXT("시 즌 기 록")); }, Hangul(19), Look.Ink)]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(&Brush->Box).Padding(FMargin(10, 8))[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("타수"), [Bats] { return FString::FromInt(Bats().ab); })]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("타율"), [Bats] { return Bats().pa > 0 ? Rate(Bats().Avg()) : FString(TEXT("-")); })]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("타점"), [Bats] { return FString::FromInt(Bats().rbi); })]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("홈런"), [Bats] { return FString::FromInt(Bats().hr); })]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("안타"), [Bats] { return FString::FromInt(Bats().h); })]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("도루"), [Bats] { return FString::FromInt(Bats().sb); })]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("출루율"), [Bats] { return Bats().pa > 0 ? Rate(Bats().Obp()) : FString(TEXT("-")); })]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(TEXT("장타율"), [Bats] { return Bats().pa > 0 ? Rate(Bats().Slg()) : FString(TEXT("-")); })]]]]]]];

	// 투구 띠: 팀마다 지금 투수의 투구 수(T)·볼(B)·스트라이크(S)·삼진(K)
	auto Count = [&](int32 Team) -> TSharedRef<SWidget>
	{
		const TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		const TCHAR* Keys[] = {TEXT("T"), TEXT("B"), TEXT("S"), TEXT("K")};
		for (int32 I = 0; I < 4; ++I)
		{
			Out->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Num([Keys, I] { return FString(Keys[I]); }, 40, Look.Ink)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Num([Now, Team, I]
					{
						const FTally& T = Now();
						const int32 V[] = {T.T[Team], T.Balls[Team], T.Strikes[Team], T.K[Team]};
						return FString::FromInt(V[I]);
					}, 40, Look.Gold)]];
		}
		return SNew(SBorder).BorderImage(&Brush->Panel).Padding(FMargin(14, 4))[Out];
	};
	const int32 Left = Look.bHomeLeft ? 1 : 0;
	const int32 Right = 1 - Left;
	const TSharedRef<SWidget> Band = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(Look.Side)[Count(Left)]
		+ SHorizontalBox::Slot().FillWidth(Look.Middle).Padding(8, 0)[SNew(SBorder).BorderImage(&Brush->Panel).Padding(FMargin(20, 0)).VAlign(VAlign_Center)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text([Now, Board, Person, Session]
				{
					// 실제 전광판처럼 그 경기 심판(CH 주심, 1·2·3루심). 명단이 없으면 다음 타자
					const TArray<FString> Ump = Session->Match() ? Crew(GetTypeHash(Session->Match().Get())) : TArray<FString>();
					if (Ump.Num() == 4)
					{
						return FString::Printf(TEXT("CH %s  1 %s  2 %s  3 %s"), *Ump[0], *Ump[1], *Ump[2], *Ump[3]);
					}
					const FKbuBoard B = Board();
					const FTally& T = Now();
					const int32 Team = B.BattingTeam();
					FString Out(TEXT("다음 타자"));
					int32 At = 0;
					for (int32 I = 0; I < 9; ++I)
					{
						At = T.Order[Team][I] == B.Batter && B.Batter.IsValid() ? I : At;
					}
					for (int32 K = 1; K <= 2; ++K)
					{
						const int32 S = (At + K) % 9;
						Out += FString::Printf(TEXT("   %d %s"), S + 1, *Person(T.Order[Team][S]));
					}
					return Out;
				}, Hangul(22), Look.Ink, ETextJustify::Left)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 14, 0)[Text([] { return FString(TEXT("경기시간")); }, Hangul(22), Look.Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170.0f)[Num([Now]
				{
					const int32 Minutes = Now().Pitches * 22 / 60; // 공 하나에 22초쯤
					return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
				}, 48, Look.Ink)]]]]
		+ SHorizontalBox::Slot().FillWidth(Look.Side)[Count(Right)];

	// 이닝 점수 줄
	auto Short = [Session, TeamOf](int32 Team) { return Session->Match() && TeamOf(Team).IsValid() ? KbuToFString(Session->Match()->Pack().GetTeam(TeamOf(Team)).shortName) : FString(); };
	auto ScoreRow = [&](int32 Team, bool bWide) -> TSharedRef<SWidget>
	{
		const int32 Size = bWide ? 38 : 30;
		const TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		Out->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(bWide ? 120.0f : 86.0f).VAlign(VAlign_Center)[Text([Short, Team] { return Short(Team); }, Hangul(bWide ? 32 : 26), Look.Ink)]];
		for (int32 I = 0; I < 12; ++I)
		{
			Out->AddSlot().FillWidth(1.0f)[Num([Now, Board, Team, I]
			{
				const FTally& T = Now();
				const int32 Runs = I == 11 ? T.LastColumn[Team] : T.Runs[Team].IsValidIndex(I) ? T.Runs[Team][I] : 0;
				return Reached(Board(), Team, I + 1) ? FString::FromInt(Runs) : FString();
			}, Size, Look.Ink)];
		}
		Out->AddSlot().AutoWidth().Padding(bWide ? 12 : 6, 0, 0, 0)[SNew(SBox).WidthOverride(bWide ? 64.0f : 48.0f)[Num([Now, Team] { return FString::FromInt(Now().R[Team]); }, Size, Look.Gold)]];
		for (int32 K = 0; K < 3; ++K)
		{
			Out->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(bWide ? 58.0f : 44.0f)[Num([Now, Team, K]
				{
					const FTally& T = Now();
					return FString::FromInt(K == 0 ? T.H[Team] : K == 1 ? T.E[Team] : T.B[Team]);
				}, Size, Look.Ink)]];
		}
		return Out;
	};
	auto Heads = [&](bool bWide) -> TSharedRef<SWidget>
	{
		const TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		Out->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(bWide ? 120.0f : 86.0f)];
		for (int32 I = 0; I < 12; ++I)
		{
			Out->AddSlot().FillWidth(1.0f)[Num([I] { return FString::FromInt(I + 1); }, 22, Look.Dim)];
		}
		const TCHAR* Keys[] = {TEXT("R"), TEXT("H"), TEXT("E"), TEXT("B")};
		for (int32 K = 0; K < 4; ++K)
		{
			Out->AddSlot().AutoWidth().Padding(K == 0 ? (bWide ? 12 : 6) : 0, 0, 0, 0)[SNew(SBox).WidthOverride(K == 0 ? (bWide ? 64.0f : 48.0f) : (bWide ? 58.0f : 44.0f))[Num([Keys, K] { return FString(Keys[K]); }, 22, K == 0 ? Look.Gold : Look.Dim)]];
		}
		return Out;
	};
	auto Lamp = [&](const TCHAR* Key, int32 FKbuBoard::* Field, int32 Max, const FLinearColor& On, int32 Size) -> TSharedRef<SWidget>
	{
		const TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(Size * 0.9f)[Num([Key] { return FString(Key); }, Size, Look.Ink)]];
		for (int32 I = 0; I < Max; ++I)
		{
			Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[SNew(STextBlock).Font(Hangul(Size)).Text(FText::FromString(TEXT("●")))
				.ColorAndOpacity_Lambda([Board, Field, I, On] { return FSlateColor(Board().*Field > I ? On : FLinearColor(0.10f, 0.11f, 0.13f)); })];
		}
		return Out;
	};
	auto Lamps = [&](int32 Size) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Lamp(TEXT("B"), &FKbuBoard::Balls, 3, FLinearColor(0.25f, 1.0f, 0.35f), Size)]
			+ SVerticalBox::Slot().AutoHeight()[Lamp(TEXT("S"), &FKbuBoard::Strikes, 2, FLinearColor(1.0f, 0.78f, 0.10f), Size)]
			+ SVerticalBox::Slot().AutoHeight()[Lamp(TEXT("O"), &FKbuBoard::Outs, 2, FLinearColor(1.0f, 0.18f, 0.12f), Size)];
	};
	auto Speed = [&]() -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.01f, 0.012f, 0.02f)).Padding(FMargin(18, 8))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text([Board] { const FKbuBoard B = Board(); return FString::Printf(TEXT("%d회%s"), B.Inning, B.bTop ? TEXT("초") : TEXT("말")); }, Hangul(30), Look.Gold)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(110.0f)[Num([Now] { return Now().Kmh > 0.0 ? FString::FromInt(FMath::RoundToInt(Now().Kmh)) : FString(); }, 64, Look.Ink, 1.0f)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(6, 0, 0, 10)[Text([] { return FString(TEXT("km/h")); }, LoadFont(TEXT("bahnschrift.ttf"), 22), Look.Ink)]]];
	};
	// bWide: 화면 너비를 다 쓰는 점수 줄 (볼카운트·구속 칸까지). 아니면 가운데 칸 안의 좁은 줄 (볼카운트만)
	auto Line = [&](bool bWide) -> TSharedRef<SWidget>
	{
		const TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		Out->AddSlot().FillWidth(1.0f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Heads(bWide)]
			+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center)[ScoreRow(Look.bHomeLeft ? 1 : 0, bWide)]
			+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center)[ScoreRow(Look.bHomeLeft ? 0 : 1, bWide)]];
		Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(bWide ? 26 : 12, 0, 10, 0)[Lamps(bWide ? 30 : 24)];
		if (bWide)
		{
			Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Speed()];
		}
		return SNew(SBorder).BorderImage(&Brush->Panel).Padding(FMargin(16, 6))[Out];
	};

	// 수비 배치도: 수비하는 팀의 위치마다 선수 이름
	auto Defense = [&](float Share) -> TSharedRef<SWidget>
	{
		const bool bThin = (900.0f * Look.Aspect - 20.0f) * Share / SumOfWidths < 420.0f;
		auto Fielding = [Board] { return 1 - Board().BattingTeam(); };
		auto At = [Now, Fielding, Person](Position P)
		{
			const FTally& T = Now();
			const int32 Team = Fielding();
			if (P == Position::Pitcher)
			{
				return Person(T.Arm[Team]);
			}
			for (int32 I = 0; I < 9; ++I)
			{
				if (T.Spot[Team][I] == P)
				{
					return Person(T.Order[Team][I]);
				}
			}
			return FString();
		};
		const TSharedRef<SConstraintCanvas> Field = SNew(SConstraintCanvas);
		Field->AddSlot().Anchors(FAnchors(0.5f, 0.62f)).Alignment(FVector2D(0.5f, 0.5f)).AutoSize(true)[SNew(SBox).WidthOverride(170.0f).HeightOverride(170.0f)
			.RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(45.0f)))).RenderTransformPivot(FVector2D(0.5f, 0.5f))[SNew(SBorder).BorderImage(&Brush->Line)]];
		const TPair<Position, FVector2D> Spots[] = {{Position::CenterField, FVector2D(0.5f, 0.08f)}, {Position::LeftField, FVector2D(0.2f, 0.22f)}, {Position::RightField, FVector2D(0.8f, 0.22f)},
			{Position::Shortstop, FVector2D(0.3f, 0.39f)}, {Position::SecondBase, FVector2D(0.7f, 0.39f)}, {Position::ThirdBase, FVector2D(0.17f, 0.57f)}, {Position::FirstBase, FVector2D(0.83f, 0.57f)},
			{Position::Pitcher, FVector2D(0.5f, 0.70f)}, {Position::Catcher, FVector2D(0.5f, 0.92f)}};
		for (const auto& S : Spots)
		{
			const Position P = S.Key;
			Field->AddSlot().Anchors(FAnchors(S.Value.X, S.Value.Y)).Alignment(FVector2D(0.5f, 0.5f)).AutoSize(true)[Text([At, P] { return At(P); }, Hangul(bThin ? 20 : 24), Look.Ink)];
		}
		return SNew(SBorder).BorderImage(&Brush->Panel).Padding(FMargin(8))[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 4)[Text([Session, TeamOf, Fielding] { return Session->Match() ? English(Session->Match()->Pack(), TeamOf(Fielding())) : FString(); }, Hangul(bThin ? 22 : 26), Look.Head)]
			+ SVerticalBox::Slot().AutoHeight()[Text([] { return FString(TEXT("수비 위치")); }, Hangul(20), Look.Label)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SBorder).BorderImage(White).BorderBackgroundColor(Look.Field).Padding(0)[Field]]];
	};

	// 투수 칸: 수비 팀 투수의 이름과 기록
	auto Pitcher = [&]() -> TSharedRef<SWidget>
	{
		const bool bOwn = Look.PitchBack.A > 0.0f;
		const FLinearColor Ink = bOwn ? Look.PitchInk : Look.Ink, Tag = bOwn ? Look.PitchLabel : Look.Label;
		auto Arm = [Board] { return Board().Pitcher; };
		auto Arms = [Session, Arm] { return Season(Session, Arm(), true).pit; };
		auto Item = [&](const TCHAR* Head, TFunction<FString()> Get) -> TSharedRef<SWidget>
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text([Head] { return FString(Head); }, Hangul(22), Tag)]
				+ SVerticalBox::Slot().AutoHeight()[Num(MoveTemp(Get), 36, Ink)];
		};
		return SNew(SBorder).BorderImage(bOwn ? &Brush->Pitch : &Brush->Panel).Padding(FMargin(16, 6))[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 20, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text([] { return FString(TEXT("투수")); }, Hangul(20), Tag, ETextJustify::Left)]
				+ SVerticalBox::Slot().AutoHeight()[Text([Person, Arm] { return Person(Arm()); }, Hangul(38), Ink, ETextJustify::Left)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Item(TEXT("투구수"), [Now, Board] { return FString::FromInt(Now().T[1 - Board().BattingTeam()]); })]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Item(TEXT("승-패"), [Arms] { const auto P = Arms(); return FString::Printf(TEXT("%d-%d"), P.w, P.l); })]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Item(TEXT("탈삼진"), [Arms] { return FString::FromInt(Arms().so); })]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Item(TEXT("ERA"), [Arms] { const auto P = Arms(); return P.outs > 0 ? FString::Printf(TEXT("%.2f"), P.Era()) : FString(TEXT("-")); })]];
	};

	// 한쪽이 수비 위치도면 다른 쪽 타순은 지금 공격하는 팀을 보여 준다 (랜더스·수원·창원·대전 실제 전광판)
	const bool bOneLineup = (Look.LeftPane == EKbuBoardPane::Defense) != (Look.RightPane == EKbuBoardPane::Defense);
	auto Pane = [&](EKbuBoardPane Kind, int32 Team, float Share) -> TSharedRef<SWidget> { return Kind == EKbuBoardPane::Defense ? Defense(Share) : Lineup(bOneLineup ? -1 : Team, Share); };
	const TSharedRef<SVerticalBox> Middle = SNew(SVerticalBox);
	if (Look.bPitcher && Look.Score != EKbuBoardScore::CenterTop)
	{
		Middle->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBox).HeightOverride(96.0f)[Pitcher()]];
	}
	if (Look.Score == EKbuBoardScore::CenterTop)
	{
		Middle->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBox).HeightOverride(150.0f)[Line(false)]];
	}
	Middle->AddSlot().FillHeight(1.0f)[Card];
	if (Look.Score == EKbuBoardScore::CenterBottom)
	{
		Middle->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).HeightOverride(150.0f)[Line(false)]];
	}
	if (Look.bPitcher && Look.Score == EKbuBoardScore::CenterTop)
	{
		Middle->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).HeightOverride(96.0f)[Pitcher()]];
	}
	const TSharedRef<SVerticalBox> Whole = SNew(SVerticalBox);
	if (Look.Score == EKbuBoardScore::Top)
	{
		Whole->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SBox).HeightOverride(176.0f)[Line(true)]];
	}
	Whole->AddSlot().FillHeight(1.0f)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(Look.Side)[Pane(Look.LeftPane, Left, Look.Side)]
		+ SHorizontalBox::Slot().FillWidth(Look.Middle).Padding(8, 0)[Middle]
		+ SHorizontalBox::Slot().FillWidth(RightShare)[Pane(Look.RightPane, Right, RightShare)]];
	if (Look.bBand)
	{
		Whole->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).HeightOverride(70.0f)[Band]];
	}
	if (Look.Score == EKbuBoardScore::Bottom)
	{
		Whole->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).HeightOverride(176.0f)[Line(true)]];
	}
	// 위젯 높이는 900 (FitBoard가 맞춘다), 낮고 긴 전광판도 글자 크기가 같다
	return SNew(SBorder).BorderImage(White).BorderBackgroundColor(Look.Back).Padding(FMargin(10, 10))[Whole];
}

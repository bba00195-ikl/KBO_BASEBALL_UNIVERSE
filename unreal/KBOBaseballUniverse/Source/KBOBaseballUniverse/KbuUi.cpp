#include "KbuUi.h"

#include "Engine/Texture2D.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Layout/Children.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "UnrealClient.h"

#include <algorithm>
#include <map>
#include <set>

using namespace kbu::match;
using kbu::PlayerId;
using kbu::TeamId;

namespace
{
const FLinearColor KbuInk(0.90f, 0.92f, 0.95f);
const FLinearColor KbuDim(0.45f, 0.50f, 0.58f);
const FLinearColor KbuPanel(0.012f, 0.018f, 0.030f, 0.92f);
const FLinearColor KbuGlass(0.005f, 0.008f, 0.014f, 0.72f);
const FLinearColor KbuButton(0.045f, 0.062f, 0.090f, 1.0f);
const FLinearColor KbuAccent(0.045f, 0.19f, 0.46f, 1.0f);
const FLinearColor KbuGood(0.30f, 0.75f, 0.35f);
const FLinearColor KbuBad(0.90f, 0.28f, 0.24f);
const FLinearColor KbuGold(0.95f, 0.68f, 0.18f);
const TCHAR* PosKo[] = {TEXT("투"), TEXT("포"), TEXT("1루"), TEXT("2루"), TEXT("3루"), TEXT("유"), TEXT("좌"), TEXT("중"), TEXT("우"), TEXT("지명")};

FString PhaseKo(kbu::universe::Phase P)
{
	using kbu::universe::Phase;
	switch (P)
	{
	case Phase::Preseason: return TEXT("시즌 준비");
	case Phase::Regular: return TEXT("정규시즌");
	case Phase::Tiebreak: return TEXT("순위결정전");
	case Phase::Postseason: return TEXT("포스트시즌");
	default: return TEXT("비시즌");
	}
}

const FSlateBrush* White()
{
	return FCoreStyle::Get().GetBrush("WhiteBrush");
}

const FSlateBrush* Round()
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 5.0f);
	return &Brush;
}

const FButtonStyle& ButtonStyle(bool bOn)
{
	auto Make = [](const FLinearColor& C)
	{
		FButtonStyle S;
		S.SetNormal(FSlateRoundedBoxBrush(C, 5.0f));
		S.SetHovered(FSlateRoundedBoxBrush(C * 1.6f + FLinearColor(0.01f, 0.01f, 0.01f, 0.0f), 5.0f));
		S.SetPressed(FSlateRoundedBoxBrush(C * 0.7f, 5.0f));
		S.SetDisabled(FSlateRoundedBoxBrush(C * 0.4f, 5.0f));
		S.SetNormalPadding(0).SetPressedPadding(0);
		return S;
	};
	static const FButtonStyle Off = Make(KbuButton);
	static const FButtonStyle On = Make(KbuAccent);
	return bOn ? On : Off;
}

FSlateFontInfo Font(int32 Size, bool bBold = false)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

TSharedRef<STextBlock> Text(const FString& S, int32 Size = 12, const FLinearColor& Color = KbuInk, bool bBold = false)
{
	return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(false);
}

TSharedRef<STextBlock> Live(TFunction<FString()> F, int32 Size = 12, const FLinearColor& Color = KbuInk, bool bBold = false)
{
	return SNew(STextBlock).Text_Lambda([F = MoveTemp(F)] { return FText::FromString(F()); }).Font(Font(Size, bBold)).ColorAndOpacity(Color);
}

TSharedRef<SWidget> Press(const FString& Label, TFunction<void()> Run, bool bOn = false, int32 Size = 12)
{
	return SNew(SButton)
		.ButtonStyle(&ButtonStyle(bOn))
		.IsFocusable(false)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.ContentPadding(FMargin(12, 6))
		.OnClicked_Lambda([Run = MoveTemp(Run)]
			{
				Run();
				return FReply::Handled();
			})[Text(Label, Size)];
}

TSharedRef<SWidget> Card(TSharedRef<SWidget> Inside, const FLinearColor& Color = KbuPanel, const FMargin& Pad = FMargin(16, 12))
{
	return SNew(SBorder).BorderImage(Round()).BorderBackgroundColor(Color).Padding(Pad)[Inside];
}

TSharedRef<SWidget> Full(TSharedRef<SWidget> Inside)
{
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.006f, 0.010f, 0.018f, 1.0f)).Padding(FMargin(36, 24))[Inside];
}
} // namespace

void SKbuUi::Construct(const FArguments& Args)
{
	Session = Args._Session;
	Side = 1;
	int32 First = 0;
	FParse::Value(FCommandLine::Get(), TEXT("KbuTab="), First);
	Tab = static_cast<ETab>(FMath::Clamp(First, 0, 13));
	FParse::Value(FCommandLine::Get(), TEXT("KbuMarket="), MarketKind); // 화면 확인용
	if (FString File; FParse::Value(FCommandLine::Get(), TEXT("KbuClicks="), File))
	{
		FFileHelper::LoadFileToStringArray(Clicks, *File);
	}
	SetVisibility(EVisibility::SelfHitTestInvisible);
	ChildSlot[SAssignNew(Body, SBox).Visibility(EVisibility::SelfHitTestInvisible)];
}

void SKbuUi::Tick(const FGeometry& Geometry, const double Time, const float Delta)
{
	SCompoundWidget::Tick(Geometry, Time, Delta);
	const auto Match = Session->Match();
	const bool bResult = Match && Match->Done();
	if (Match && Session->Human() && !Session->bSeenHelp && !FApp::IsUnattended())
	{
		Session->bSeenHelp = true;
		Session->SettingsChanged();
		ShowHelp(true);
	}
	if (Built != Session->GetRevision() || bResult != bBuiltResult)
	{
		Built = Session->GetRevision();
		bBuiltResult = bResult;
		OptionBox.Reset();
		ShownOptions.Reset();
		ShownSelected = -1;
		LogEvents = 0;
		Body->SetContent(Build());
	}
	if (Match)
	{
		UpdateOptions();
		UpdateLog();
	}
	if (!Clicks.IsEmpty())
	{
		RunClicks();
	}
}

void SKbuUi::ShowHelp(bool bOn)
{
	bHelp = bOn;
	Session->Hold(bOn);
	Session->Touch();
}

FString SKbuUi::TeamName(TeamId T) const
{
	const auto Data = Session->Data();
	return T.IsValid() && Data && T.value < Data->Pack.teams.size() ? KbuToFString(Data->Pack.GetTeam(T).nameKo) : TEXT("-");
}

FLinearColor SKbuUi::TeamColor(TeamId T) const
{
	const auto Data = Session->Data();
	const auto* Kit = Data && T.IsValid() && T.value < Data->Pack.teams.size() ? Data->Pack.appearance.FindKit(Data->Pack.GetTeam(T).sourceId) : nullptr;
	const uint32 C = Kit ? Kit->primary : 0x1F3A5F;
	return FLinearColor(FColor((C >> 16) & 0xFF, (C >> 8) & 0xFF, C & 0xFF));
}

// 로고 파일(81x59)은 처음 쓸 때 한 번 읽는다. 작게 그릴 것은 미리 줄여 두어야 글자가 뭉개지지 않는다
const FSlateBrush* SKbuUi::Logo(TeamId T, bool bBig) const
{
	struct FPair
	{
		FSlateBrush Big;
		FSlateBrush Small;
		bool bGood = false;
	};
	static TMap<FString, TUniquePtr<FPair>> Cache;
	const auto Data = Session->Data();
	if (!Data || !T.IsValid() || T.value >= Data->Pack.teams.size())
	{
		return nullptr;
	}
	const auto& Unit = Data->Pack.GetTeam(T);
	const FString Id = KbuToFString((Unit.parent.IsValid() ? Data->Pack.GetTeam(Unit.parent) : Unit).sourceId).Replace(TEXT("kbo:"), TEXT(""));
	TUniquePtr<FPair>& Kept = Cache.FindOrAdd(Id);
	if (!Kept)
	{
		Kept = MakeUnique<FPair>();
		const FString Pack = FKbuCoreData::FindPackDirectory();
		for (const TCHAR* Up : {TEXT("../../logos"), TEXT("../logos")}) // 개발: 저장소 data/logos, 패키지: KbuData/logos
		{
			const FString File = FPaths::ConvertRelativePathToFull(Pack / Up / Id + TEXT(".png"));
			FImage Whole;
			if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File, Whole))
			{
				continue;
			}
			Whole.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			auto Fill = [](const FImage& From, FSlateBrush& To)
			{
				if (UTexture2D* Made = FImageUtils::CreateTexture2DFromImage(From))
				{
					Made->AddToRoot();
					To.SetResourceObject(Made);
					To.ImageSize = FVector2D(From.SizeX, From.SizeY);
					To.DrawAs = ESlateBrushDrawType::Image;
					return true;
				}
				return false;
			};
			FImage Less;
			Whole.ResizeTo(Less, Whole.SizeX / 2, Whole.SizeY / 2, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			Kept->bGood = Fill(Whole, Kept->Big) && Fill(Less, Kept->Small);
			break;
		}
	}
	return !Kept->bGood ? nullptr : bBig ? &Kept->Big : &Kept->Small;
}

TSharedRef<SWidget> SKbuUi::Badge(TeamId T, float Height) const
{
	const FSlateBrush* Brush = Logo(T, Height > 26.0f);
	if (!Brush)
	{
		return SNew(SBox);
	}
	return SNew(SBox).WidthOverride(Height * 81.0f / 59.0f).HeightOverride(Height)[SNew(SImage).Image(Brush)];
}

TeamId SKbuUi::TeamByName(const FString& Name) const
{
	const auto Data = Session->Data();
	if (NameTeams.IsEmpty() && Data)
	{
		for (std::size_t I = 0; I < Data->Pack.teams.size(); ++I)
		{
			const TeamId T(static_cast<uint32>(I));
			NameTeams.Add(KbuToFString(Data->Pack.teams[I].nameKo), T);
			NameTeams.Add(KbuToFString(Data->Pack.teams[I].shortName), T);
		}
	}
	const TeamId* Found = Name.IsEmpty() ? nullptr : NameTeams.Find(Name);
	return Found ? *Found : TeamId();
}

FString SKbuUi::PlayerName(PlayerId Id) const
{
	const auto Match = Session->Match();
	const auto& Pack = Match ? Match->Pack() : World().Pack();
	return Id.IsValid() ? KbuToFString(Pack.GetPlayer(Id).nameKo) : TEXT("-");
}

void SKbuUi::Say(const FString& Result)
{
	// 규칙 이름(roster.contractedMax: 등)은 떼고 설명만 보여 준다
	int32 At = 0;
	while (At < Result.Len() && (FChar::IsAlnum(Result[At]) || Result[At] == TEXT('.') || Result[At] == TEXT('_')) && Result[At] < 128)
	{
		++At;
	}
	Session->Message = At > 0 && Result.Mid(At, 2) == TEXT(": ") ? Result.Mid(At + 2) : Result;
	bLineupLoaded = false;
	Session->Touch();
}

void SKbuUi::OpenPlayer(PlayerId Id)
{
	Selected = Id;
	DuelPick = -1;
	bAskRelease = false;
	Tab = ETab::Player;
	Session->Touch();
}

TSharedRef<SWidget> SKbuUi::Build()
{
	if (bHelp)
	{
		return Help();
	}
	switch (Session->Screen())
	{
	case EKbuScreen::NewFranchise: return NewFranchise();
	case EKbuScreen::Friendly: return Friendly();
	case EKbuScreen::Practice: return PracticeRoom();
	case EKbuScreen::Franchise: return Franchise();
	case EKbuScreen::Game: return Session->Replaying() ? ClipBar() : bBuiltResult ? GameResult() : Game();
	default: return Title();
	}
}

// ---------------------------------------------------------------- 공통 조각

TSharedRef<SWidget> SKbuUi::Table(const TArray<FColumn>& Columns, const TArray<FRow>& Rows, float ScrollToRow, const FString& Key)
{
	// 구단 칸에는 이름 앞에 로고를 놓는다. 좁은 칸은 그만큼 넓힌다
	TArray<bool> Marked;
	for (int32 I = 0; I < Columns.Num(); ++I)
	{
		const FString& Head = Columns[I].Name;
		const bool bMaybe = Head.IsEmpty() || Head == TEXT("구단") || Head == TEXT("팀") || Head == TEXT("상대") || Head == TEXT("소속");
		Marked.Add(bMaybe && Rows.ContainsByPredicate([this, I](const FRow& R) { return R.Cells.IsValidIndex(I) && Logo(TeamByName(R.Cells[I])) != nullptr; }));
	}
	auto Line = [this, &Columns, &Marked](const TArray<FString>& Cells, const FLinearColor& Color, bool bBold)
	{
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		for (int32 I = 0; I < Columns.Num(); ++I)
		{
			const FString Cell = Cells.IsValidIndex(I) ? Cells[I] : FString();
			const TSharedRef<SWidget> Word = SNew(STextBlock)
				.Text(FText::FromString(Cell))
				.Font(Font(11, bBold))
				.ColorAndOpacity(Color)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis);
			const TeamId T = Marked[I] && !bBold ? TeamByName(Cell) : TeamId();
			const float Wide = Columns[I].Width + (Marked[I] && Columns[I].Width < 100.0f ? 26.0f : 0.0f);
			Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(Wide).Padding(FMargin(6, 3))[!Logo(T) ? Word : StaticCastSharedRef<SWidget>(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, -3, 5, -3)[Badge(T, 17)]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Word])]];
		}
		return Box;
	};
	TArray<FString> Names;
	for (const FColumn& C : Columns)
	{
		Names.Add(C.Name);
	}
	TSharedRef<SScrollBox> List = SNew(SScrollBox).OnUserScrolled_Lambda([this, Key](float Offset) { if (!Key.IsEmpty()) { Scrolls.Add(Key, Offset); } });
	TSharedPtr<SWidget> Focus;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const FRow& R = Rows[I];
		TSharedRef<SHorizontalBox> Box = Line(R.Cells, R.Color.Get(KbuInk), false);
		if (!R.Button.IsEmpty())
		{
			Box->AddSlot().AutoWidth().Padding(4, 1)[Press(R.Button, R.Run, false, 10)];
		}
		const FLinearColor Back = R.bMark ? KbuAccent * 0.6f : FLinearColor(1, 1, 1, I % 2 == 0 ? 0.0f : 0.018f);
		TSharedRef<SBorder> Row = SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Back).Padding(0)[Box];
		if (R.Click)
		{
			Row->SetCursor(EMouseCursor::Hand);
			Row->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([Run = R.Click](const FGeometry&, const FPointerEvent&)
				{
					Run();
					return FReply::Handled();
				}));
		}
		if (I == static_cast<int32>(ScrollToRow))
		{
			Focus = Row;
		}
		List->AddSlot()[Row];
	}
	if (Focus)
	{
		List->ScrollDescendantIntoView(Focus, false, EDescendantScrollDestination::Center);
	}
	else if (const float* Kept = Scrolls.Find(Key))
	{
		List->SetScrollOffset(*Kept);
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Line(Names, KbuDim, true)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[List];
}

TSharedRef<SWidget> SKbuUi::Teams(int32 Chosen, TFunction<void(int32)> Pick)
{
	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(4);
	const auto Data = Session->Data();
	const auto List = Data ? Data->Pack.TopTeams() : std::vector<TeamId>();
	for (int32 I = 0; I < static_cast<int32>(List.size()); ++I)
	{
		Grid->AddSlot(I % 5, I / 5)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(TeamColor(List[I]))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Badge(List[I], 34)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SBox).HeightOverride(40).MinDesiredWidth(150)[Press(TeamName(List[I]), [Pick, I] { Pick(I); }, I == Chosen)]]];
	}
	return Grid;
}

TSharedRef<SWidget> SKbuUi::Choice(const FString& Label, const TArray<FString>& Names, int32 Chosen, TFunction<void(int32)> Pick)
{
	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
	Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(130)[Text(Label, 12, KbuDim)]];
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		Box->AddSlot().AutoWidth().Padding(2, 2)[Press(Names[I], [Pick, I] { Pick(I); }, I == Chosen, 11)];
	}
	return Box;
}

TSharedRef<SWidget> SKbuUi::Settings()
{
	UKbuSession* S = Session;
	TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox);
	Parts->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(130)[Text(TEXT("직접 할 것"), 12, KbuDim)]];
	const TPair<const TCHAR*, bool*> Flags[] = {{TEXT("투구"), &S->bPitch}, {TEXT("타격"), &S->bBat}, {TEXT("작전"), &S->bTactics}, {TEXT("주루"), &S->bRunning},
		{TEXT("주요 상황만"), &S->bClutchOnly}};
	for (const auto& [Name, Flag] : Flags)
	{
		Parts->AddSlot().AutoWidth().Padding(2, 2)[Press(Name, [S, Flag] { *Flag = !*Flag; S->SettingsChanged(); }, *Flag, 11)];
	}
	const int32 Delays[] = {0, 30, 60, 90, 120};
	int32 Delay = 0;
	for (int32 I = 0; I < 5; ++I)
	{
		Delay = S->LatencyMs == Delays[I] ? I : Delay;
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("투구 방식"), {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")}, S->PitchKind,
			[S](int32 I) { S->PitchKind = I; S->SettingsChanged(); })]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("타격 방식"), {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")}, S->BatKind,
			[S](int32 I) { S->BatKind = I; S->SettingsChanged(); })]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("타격 때 공 속도"), {TEXT("실제 속도"), TEXT("1.5배 느리게"), TEXT("2배 느리게")}, S->SlowIndex,
			[S](int32 I) { S->SlowIndex = I; S->SettingsChanged(); })]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(S->Screen() == EKbuScreen::Practice ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible)[Parts]]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("화질"), {TEXT("낮음"), TEXT("보통"), TEXT("높음")}, S->Quality, [S](int32 I) { S->Quality = I; S->SettingsChanged(); S->ApplyQuality(); })]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("소리"), {TEXT("끔"), TEXT("작게"), TEXT("보통")}, S->Volume, [S](int32 I) { S->Volume = I; S->SettingsChanged(); })]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("화면 지연 보정"), {TEXT("없음"), TEXT("30ms"), TEXT("60ms"), TEXT("90ms"), TEXT("120ms")}, Delay,
			[S, Delays](int32 I) { S->LatencyMs = Delays[I]; S->SettingsChanged(); })];
}

// ---------------------------------------------------------------- 첫 화면·친선 경기

TSharedRef<SWidget> SKbuUi::Title()
{
	UKbuSession* S = Session;
	auto Item = [](TSharedRef<SWidget> W) { return SNew(SBox).WidthOverride(320).HeightOverride(46)[W]; };
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 60, 0, 4)[Text(TEXT("KBO BASEBALL UNIVERSE"), 34, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 36)[Text(S->Data() ? TEXT("한 구단을 맡아 시즌을 치르거나, 한 경기만 합니다") : TEXT("데이터 팩을 읽지 못했습니다"), 13, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4)[Item(Press(TEXT("새 구단 운영"), [S] { S->Go(EKbuScreen::NewFranchise); }, true, 14))]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4)[Item(Press(TEXT("친선 경기"), [S] { S->Go(EKbuScreen::Friendly); }, false, 14))]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4)[Item(Press(TEXT("투구·타격 연습"), [S] { S->Message.Reset(); S->Go(EKbuScreen::Practice); }, false, 14))]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4)[Item(Press(TEXT("조작 안내와 설정"), [this] { ShowHelp(true); }, false, 14))]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4)[Item(Press(TEXT("끝내기"), [] { FPlatformMisc::RequestExit(false); }, false, 14))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 26, 0, 6)[Text(S->SaveFiles().IsEmpty() ? TEXT("") : TEXT("저장한 구단"), 13, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Left)[SNew(SBox).WidthOverride(900)[SNew(SScrollBox) + SScrollBox::Slot()[Saves()]]]
		+ SVerticalBox::Slot().AutoHeight()[Text(S->Message, 12, KbuGold)]);
}

TSharedRef<SWidget> SKbuUi::NewFranchise()
{
	UKbuSession* S = Session;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Text(TEXT("맡을 구단"), 24, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Teams(Club, [this](int32 I) { Club = I; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 18)[Text(TEXT("라인업·선발·경기는 직접 맡고, 로스터·계약·드래프트는 AI 가 시작합니다. 구단 홈에서 언제든 바꿀 수 있습니다."), 12, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("시작"), [this, S]
				{
					S->NewFranchise(S->Data()->Pack.TopTeams()[Club], FPlatformTime::Cycles64() % 1000000 + 1);
					Tab = ETab::Home;
				}, true, 14)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[Press(TEXT("뒤로"), [S] { S->Go(EKbuScreen::Title); }, false, 14)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)[Text(S->Message, 12, KbuGold)]);
}

TSharedRef<SWidget> SKbuUi::Friendly()
{
	UKbuSession* S = Session;
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Text(TEXT("친선 경기"), 24, KbuInk, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Text(TEXT("원정"), 13, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Teams(Away, [this](int32 I) { Away = I; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 4)[Text(TEXT("홈"), 13, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Teams(HomeTeam, [this](int32 I) { HomeTeam = I; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Choice(TEXT("내 팀"), {TEXT("원정"), TEXT("홈"), TEXT("관전")}, Side, [this](int32 I) { Side = I; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("시간"), {TEXT("낮"), TEXT("밤")}, S->FriendlyTime, [S](int32 I) { S->FriendlyTime = I; S->SettingsChanged(); })]
		+ SVerticalBox::Slot().AutoHeight()[Settings()]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 16)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("경기 시작"), [this, S]
				{
					const auto List = S->Data()->Pack.TopTeams();
					S->StartFriendly(List[Away], List[HomeTeam], Side, FPlatformTime::Cycles64() % 1000000 + 1);
				}, true, 14)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[Press(TEXT("뒤로"), [S] { S->Go(EKbuScreen::Title); }, false, 14)]]
		+ SVerticalBox::Slot().AutoHeight()[Text(S->Message, 12, KbuGold)]);
}

TSharedRef<SWidget> SKbuUi::PracticeRoom()
{
	using namespace kbu::domain;
	UKbuSession* S = Session;
	const auto Data = S->Data();
	if (!Data)
	{
		return Title();
	}
	const auto& Pack = Data->Pack;
	const auto List = Pack.TopTeams();
	Plan.Mine = List[PracticeTeam];
	Plan.Rival = List[PracticeRival];
	// 선수 고르기: 맨 위는 AI 에게 맡기는 줄
	auto Picker = [this, &Pack](TeamId T, bool bPitchers, const TCHAR* Any, PlayerId FKbuPractice::* Slot, const FString& Key)
	{
		TArray<TPair<int32, PlayerId>> Who;
		for (const PlayerId Id : Pack.GetTeam(T).roster)
		{
			const auto& Pl = Pack.GetPlayer(Id);
			if (bPitchers ? Pl.CanPitch() : Pl.role != RegisteredRole::Pitcher)
			{
				const int32 Score = bPitchers ? Pl.Pit(PitAttr::Stf) + Pl.Pit(PitAttr::Ctl) + Pl.Pit(PitAttr::Cmd) + Pl.Pit(PitAttr::Brk)
											  : Pl.Bat(BatAttr::ConL) + Pl.Bat(BatAttr::ConR) + Pl.Bat(BatAttr::PowL) + Pl.Bat(BatAttr::PowR);
				Who.Emplace(Score, Id);
			}
		}
		Who.StableSort([](const auto& A, const auto& B) { return A.Key > B.Key; });
		const bool bKnown = Who.ContainsByPredicate([&](const auto& E) { return E.Value == Plan.*Slot; });
		Plan.*Slot = bKnown ? Plan.*Slot : PlayerId();
		TArray<FRow> Rows;
		FRow First;
		First.Cells = {Any};
		First.bMark = !(Plan.*Slot).IsValid();
		First.Click = [this, Slot] { Plan.*Slot = PlayerId(); Session->Touch(); };
		Rows.Add(MoveTemp(First));
		for (const auto& [Score, Id] : Who)
		{
			const auto& Pl = Pack.GetPlayer(Id);
			FRow R;
			R.Cells = {KbuToFString(Pl.nameKo)};
			R.Cells.Append(bPitchers ? TArray<FString>{Pl.throws == Hand::Left ? TEXT("좌투") : TEXT("우투"), FString::Printf(TEXT("%.0fkm"), Pl.fastballKmh), FString::Printf(TEXT("구위 %d  제구 %d  변화 %d"), Pl.Pit(PitAttr::Stf), Pl.Pit(PitAttr::Ctl), Pl.Pit(PitAttr::Brk))}
								 : TArray<FString>{Pl.bats == BatSide::Left ? TEXT("좌타") : Pl.bats == BatSide::Switch ? TEXT("양타") : TEXT("우타"), PosKo[PositionIndex(Pl.primaryPosition)], FString::Printf(TEXT("컨택 %d  파워 %d  선구 %d"), (Pl.Bat(BatAttr::ConL) + Pl.Bat(BatAttr::ConR)) / 2, (Pl.Bat(BatAttr::PowL) + Pl.Bat(BatAttr::PowR)) / 2, Pl.Bat(BatAttr::Eye))});
			R.bMark = Plan.*Slot == Id;
			R.Click = [this, Slot, Id] { Plan.*Slot = Id; Session->Touch(); };
			Rows.Add(MoveTemp(R));
		}
		return Table({{TEXT("선수"), 190}, {TEXT(""), 50}, {TEXT(""), 64}, {TEXT(""), 220}}, Rows, -1.0f, Key + FString::FromInt(static_cast<int32>(T.value)));
	};
	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	Right->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(Plan.bBatting ? TEXT("내 타자 (한 명을 고르면 그 선수만 계속 칩니다)") : TEXT("내 투수"), 13, KbuGold, true)];
	Right->AddSlot().FillHeight(1.0f)[Picker(Plan.Mine, !Plan.bBatting, Plan.bBatting ? TEXT("타선 차례대로") : TEXT("선발진 차례대로"), &FKbuPractice::Who, TEXT("drill0"))];
	if (Plan.bBatting)
	{
		Right->AddSlot().AutoHeight().Padding(0, 14, 0, 6)[Text(TEXT("상대 투수"), 13, KbuGold, true)];
		Right->AddSlot().FillHeight(1.0f)[Picker(Plan.Rival, true, TEXT("선발진 차례대로"), &FKbuPractice::Against, TEXT("drill1"))];
	}
	else
	{
		Plan.Against = PlayerId();
	}
	return Full(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 24, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("투구·타격 연습"), 24, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Text(TEXT("1회초만 되풀이합니다. 3아웃이 되면 저절로 다시 시작하고, 기록은 저장되지 않습니다"), 12, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("연습할 것"), {TEXT("투구"), TEXT("타격")}, Plan.bBatting ? 1 : 0, [this](int32 I) { Plan.bBatting = I == 1; Plan.Who = PlayerId(); Session->Touch(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Text(TEXT("내 팀"), 13, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Teams(PracticeTeam, [this](int32 I) { PracticeTeam = I; Session->Touch(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 4)[Text(TEXT("상대 팀"), 13, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Teams(PracticeRival, [this](int32 I) { PracticeRival = I; Session->Touch(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Choice(TEXT("시간"), {TEXT("낮"), TEXT("밤")}, S->FriendlyTime, [S](int32 I) { S->FriendlyTime = I; S->SettingsChanged(); })]
			+ SVerticalBox::Slot().AutoHeight()[Settings()]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 16)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("연습 시작"), [this, S] { S->StartPractice(Plan); }, true, 14)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[Press(TEXT("뒤로"), [S] { S->Message.Reset(); S->Go(EKbuScreen::Title); }, false, 14)]]
			+ SVerticalBox::Slot().AutoHeight()[Text(S->Message, 12, KbuGold)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Card(Right)]);
}

TSharedRef<SWidget> SKbuUi::PracticeCard()
{
	UKbuSession* S = Session;
	const bool bBat = S->Practice()->bBatting;
	auto Share = [](int32 Part, int32 Whole) { return Whole > 0 ? FString::Printf(TEXT("%.0f%%"), 100.0 * Part / Whole) : FString(TEXT("-")); };
	auto First = [S, bBat, Share]
	{
		const FKbuPracticeScore P = S->PracticeScore();
		return bBat ? FString::Printf(TEXT("타석 %d   안타 %d   홈런 %d   삼진 %d   볼넷 %d"), P.Batters, P.Hits, P.Homers, P.Strikeouts, P.Walks)
					: FString::Printf(TEXT("투구 %d   스트라이크 %s   삼진 %d   볼넷 %d   안타 %d"), P.Pitches, *Share(P.Strikes, P.Pitches), P.Strikeouts, P.Walks, P.Hits);
	};
	auto Second = [S, bBat, Share]
	{
		const FKbuSkill K = S->PracticeSkill();
		if (bBat)
		{
			const FKbuPracticeScore P = S->PracticeScore();
			const double Lean = K.Swings > 0 ? K.SignedMs / K.Swings : 0.0;
			return FString::Printf(TEXT("스윙 %d   맞힌 공 %s   정타 타이밍 %s   가장 빠른 타구 %.0fkm/h\n"), K.Swings, *Share(P.Contacts, P.Contacts + P.Misses), *Share(K.OnTime, K.Swings), P.BestKmh) +
				(K.Swings > 0 ? FString::Printf(TEXT("타이밍이 평균 %.0fms 어긋남%s"), K.OffMs / K.Swings, Lean < -8.0 ? TEXT(" (빠른 편)") : Lean > 8.0 ? TEXT(" (늦은 편)") : TEXT("")) : FString(TEXT("공이 홈에 닿는 순간에 맞춰 치세요")));
		}
		return S->PitchKind == 3 ? FString(TEXT("클래식은 미터가 없습니다"))
			: K.Pitches > 0 ? FString::Printf(TEXT("미터 정확도 평균 %.0f%%   직전 %.0f%%"), 100.0 * K.Quality / K.Pitches, 100.0 * K.LastQuality) : FString(TEXT("초록 칸(또는 가장 작은 원)에서 멈추세요"));
	};
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[Text(bBat ? TEXT("타격 연습") : TEXT("투구 연습"), 14, KbuGold, true)];
	Box->AddSlot().AutoHeight().Padding(0, 4)[Live(First, 12)];
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Live(Second, 12)];
	if (bBat)
	{
		Box->AddSlot().AutoHeight()[Choice(TEXT("타격 방식"), {TEXT("타이밍만"), TEXT("커서 타격"), TEXT("존 타격")}, S->BatKind, [S](int32 I) { S->BatKind = I; S->SettingsChanged(); })];
		Box->AddSlot().AutoHeight()[Choice(TEXT("공 속도"), {TEXT("실제"), TEXT("1.5배 느리게"), TEXT("2배 느리게")}, S->SlowIndex, [S](int32 I) { S->SlowIndex = I; S->SettingsChanged(); })];
	}
	else
	{
		Box->AddSlot().AutoHeight()[Choice(TEXT("투구 방식"), {TEXT("미터 2단계"), TEXT("미터 3단계"), TEXT("핀포인트"), TEXT("클래식")}, S->PitchKind, [S](int32 I) { S->PitchKind = I; S->SettingsChanged(); })];
	}
	return Card(Box, KbuGlass, FMargin(14, 10));
}
// ---------------------------------------------------------------- 구단 운영

TSharedRef<SWidget> SKbuUi::Franchise()
{
	UKbuSession* S = Session;
	const auto F = S->Franchise();
	if (!F)
	{
		return Title();
	}
	if (F->Advancing())
	{
		return Full(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 120, 0, 8)[Text(TEXT("시즌 진행 중"), 28, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)[Text(TEXT("우리 경기가 있는 날에는 경기 화면으로 넘어갑니다"), 13, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Choice(TEXT("우리 경기"), {TEXT("직접"), TEXT("관전"), TEXT("결과만")}, S->LiveMode, [S](int32 I) { S->LiveMode = I; S->SettingsChanged(); })]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Press(TEXT("오늘까지만 하고 멈추기"), [F] { F->CancelAdvance(); })]);
	}
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	const TCHAR* Names[] = {TEXT("홈"), TEXT("로스터"), TEXT("라인업"), TEXT("일정"), TEXT("순위"), TEXT("기록"), TEXT("선수"), TEXT("거래 기록"), TEXT("영입·계약"), TEXT("시상·역대"), TEXT("살림·코치"), TEXT("선수 찾기"), TEXT("부상·군 복무"), TEXT("선수 비교"), TEXT("새 소식")};
	for (int32 I : {0, 14, 1, 2, 12, 8, 3, 4, 5, 11, 6, 9, 10, 7})
	{
		Tabs->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Press(Names[I], [this, I] { Tab = static_cast<ETab>(I); Session->Touch(); }, static_cast<int32>(Tab) == I)];
	}
	TSharedPtr<SWidget> Page;
	switch (Tab)
	{
	case ETab::Roster: Page = Roster(); break;
	case ETab::Lineup: Page = Lineup(); break;
	case ETab::Schedule: Page = Schedule(); break;
	case ETab::Standings: Page = Standings(); break;
	case ETab::Records: Page = Records(); break;
	case ETab::Player: Page = PlayerPage(); break;
	case ETab::Transactions: Page = Transactions(); break;
	case ETab::Market: Page = Market(); break;
	case ETab::Honors: Page = Honors(); break;
	case ETab::Office: Page = Office(); break;
	case ETab::Search: Page = Search(); break;
	case ETab::Away: Page = Absent(); break;
	case ETab::Compare: Page = Compare(); break;
	case ETab::News: Page = NewsPage(); break;
	default: Page = Home(); break;
	}
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Header()]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)[Tabs]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Page.ToSharedRef()]);
}

TSharedRef<SWidget> SKbuUi::Header()
{
	UKbuSession* S = Session;
	const auto F = S->Franchise();
	const auto& W = World();
	const auto* Season = W.Season(0);
	FString Record;
	for (const auto& R : W.Standings(0))
	{
		if (R.team == F->Team())
		{
			Record = FString::Printf(TEXT("%d위  %d승 %d패 %d무  %.3f"), R.displayRank, R.wins, R.losses, R.ties, R.pct);
		}
	}
	TSharedRef<SHorizontalBox> Go = SNew(SHorizontalBox);
	const TPair<const TCHAR*, EKbuAdvance> Steps[] = {{TEXT("다음 우리 경기"), EKbuAdvance::NextGame}, {TEXT("하루"), EKbuAdvance::Day}, {TEXT("일주일"), EKbuAdvance::Week},
		{TEXT("정규시즌 끝까지"), EKbuAdvance::RegularEnd}, {TEXT("다음 시즌 개막까지"), EKbuAdvance::NextSeason}};
	for (const auto& [Name, Mode] : Steps)
	{
		Go->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Press(Name, [S, Mode] { S->Advance(Mode); }, Mode == EKbuAdvance::NextGame)];
	}
	Go->AddSlot().FillWidth(1.0f)[SNew(SBox)];
	Go->AddSlot().AutoWidth().Padding(4, 0)[Press(TEXT("저장"), [this, S, F] { F->Save(S->Message); S->Touch(); })];
	Go->AddSlot().AutoWidth()[Press(TEXT("저장하고 첫 화면"), [S] { S->CloseFranchise(); })];
	const FString Status = S->Message.IsEmpty() ? F->Status() : S->Message;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(8).HeightOverride(34)[SNew(SImage).Image(White()).ColorAndOpacity(TeamColor(F->Team()))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, -6, 12, -6)[Badge(F->Team(), 46)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TeamName(F->Team()), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(20, 0)[Text(KbuToFString(W.State().date.ToString()) + TEXT("  ") + (Season ? PhaseKo(Season->phase) : FString()), 14, KbuDim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(Record, 14, KbuGold)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 6)[Go]
		+ SVerticalBox::Slot().AutoHeight()[Text(Status, 11, KbuDim)];
}

TSharedRef<SWidget> SKbuUi::Home()
{
	UKbuSession* S = Session;
	const auto F = S->Franchise();
	const auto& W = World();
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	auto Add = [&Left](TSharedRef<SWidget> Widget, float Top = 4.0f) { Left->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[Widget]; };
	if (const auto* G = W.NextGameOf(F->Team()))
	{
		const bool bHome = G->home == F->Team();
		Add(Text(TEXT("다음 경기"), 12, KbuDim));
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(KbuToFString(G->date.ToString()) + (bHome ? TEXT("  홈") : TEXT("  원정")), 16, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 8, 0)[Badge(bHome ? G->away : G->home, 34)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TeamName(bHome ? G->away : G->home), 16, KbuInk, true)]);
	}
	else
	{
		Add(Text(TEXT("남은 경기가 없습니다"), 14, KbuDim));
	}
	for (const auto& D : W.State().decisions)
	{
		if (D.team != F->Team() || D.answer >= 0)
		{
			continue;
		}
		auto Answer = [this, F, Id = D.id](const char* A) { Say(F->Command("answer", {std::to_string(Id), A})); };
		auto Detail = [&W](const std::vector<PlayerId>& List)
		{
			TArray<FString> Out;
			for (const PlayerId Id : List)
			{
				Out.Add(FString::Printf(TEXT("%s (%d세, OVR %d)"), *KbuToFString(W.Pack().GetPlayer(Id).nameKo), W.Age(Id, W.State().date.Year()), W.Overall(Id)));
			}
			return FString::Join(Out, TEXT(", "));
		};
		Add(Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Text(D.kind == "trade_offer" ? TEXT("내주는 선수: ") + Detail(D.give) + TEXT("\n받는 선수: ") + Detail(D.get) : FString(), 12)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(KbuToFString(D.text))).Font(Font(12)).ColorAndOpacity(KbuGold).AutoWrapText(true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("수락"), [Answer] { Answer("yes"); }, true, 11)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[Press(TEXT("거절"), [Answer] { Answer("no"); }, false, 11)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(KbuToFString(D.deadline.ToString()) + (D.value > 0 ? TEXT(" 까지 답하지 않으면 수락한 것으로 처리됩니다") : TEXT(" 까지 답하지 않으면 거절한 것으로 처리됩니다")), 11, KbuDim)]]),
			10);
	}
	if (const auto* U = W.User(F->Team()))
	{
		Add(Text(TEXT("누가 맡을까요"), 12, KbuDim), 18);
		const TTuple<const TCHAR*, const char*, bool> Areas[] = {{TEXT("로스터"), "roster", U->aiRoster}, {TEXT("계약·트레이드"), "contract", U->aiContract},
			{TEXT("드래프트"), "draft", U->aiDraft}, {TEXT("경기 운영"), "game", U->aiGame}};
		for (const auto& [Name, Key, bAi] : Areas)
		{
			Add(Choice(Name, {TEXT("내가"), TEXT("AI")}, bAi ? 1 : 0, [this, F, K = std::string(Key)](int32 I) { Say(F->Command("delegate", {K, I == 1 ? "ai" : "user"})); }), 0);
		}
	}
	Add(Text(TEXT("경기 설정"), 12, KbuDim), 18);
	Add(Choice(TEXT("우리 경기"), {TEXT("직접"), TEXT("관전"), TEXT("결과만")}, S->LiveMode, [S](int32 I) { S->LiveMode = I; S->SettingsChanged(); }), 0);
	Add(Settings(), 0);
	Add(SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Press(TEXT("조작 안내 보기"), [this] { ShowHelp(true); }, false, 11)], 8);

	// 큰 소식 몇 개: 우리 구단과 리그의 큰 소식, 새것부터
	TSharedRef<SVerticalBox> Heads = SNew(SVerticalBox);
	const auto& Wire = F->Desk().Items();
	int32 Shown = 0;
	for (auto It = Wire.rbegin(); It != Wire.rend() && Shown < 5; ++It)
	{
		if (It->weight >= 3 || (It->weight >= 2 && std::find(It->teams.begin(), It->teams.end(), F->Team()) != It->teams.end()))
		{
			Heads->AddSlot().AutoHeight().Padding(0, 1)[NewsLine(*It, false)];
			++Shown;
		}
	}
	if (Shown == 0)
	{
		Heads->AddSlot().AutoHeight()[Text(TEXT("아직 큰 소식이 없습니다"), 12, KbuDim)];
	}

	TSharedRef<SScrollBox> News = SNew(SScrollBox);
	const TArray<FString> Lines = F->Notices();
	for (int32 I = Lines.Num() - 1; I >= 0; --I)
	{
		News->AddSlot().Padding(0, 2)[SNew(STextBlock).Text(FText::FromString(Lines[I])).Font(Font(12)).ColorAndOpacity(KbuInk).AutoWrapText(true)];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0, 0, 12, 0)[Card(SNew(SScrollBox) + SScrollBox::Slot()[Left])]
		+ SHorizontalBox::Slot().FillWidth(0.45f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Text(TEXT("큰 소식"), 12, KbuDim)]
					+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("모두 보기"), [this] { Tab = ETab::News; Session->Touch(); }, false, 10)]]
				+ SVerticalBox::Slot().AutoHeight()[Heads])]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("진행 기록"), 12, KbuDim)]
				+ SVerticalBox::Slot().FillHeight(1.0f)[News])]];
}

// ---------------------------------------------------------------- 새 소식

// 소식 한 줄. 선수나 경기가 걸려 있으면 바로 열 수 있다
TSharedRef<SWidget> SKbuUi::NewsLine(const kbu::universe::NewsItem& N, bool bFull)
{
	const auto Mine = std::find(N.teams.begin(), N.teams.end(), Session->Franchise()->Team());
	const TeamId T = Mine != N.teams.end() ? *Mine : N.teams.empty() ? TeamId() : N.teams.front();
	const FLinearColor Ink = N.weight >= 3 ? KbuGold : KbuInk;
	TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(KbuToFString(N.title))).Font(Font(bFull && N.weight >= 3 ? 15 : 12, N.weight >= 2)).ColorAndOpacity(Ink).AutoWrapText(true)];
	if (bFull && !N.body.empty())
	{
		Words->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Text(FText::FromString(KbuToFString(N.body))).Font(Font(11)).ColorAndOpacity(KbuDim).AutoWrapText(true)];
	}
	const auto Day = N.date.ToYmd();
	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(4).HeightOverride(bFull ? 26 : 16)[SNew(SImage).Image(White()).ColorAndOpacity(T.IsValid() ? TeamColor(T) : KbuDim)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(bFull ? 44 : 30).HAlign(HAlign_Left).VAlign(VAlign_Center)[Badge(T, bFull ? 26 : 16)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(70)[Text(FString::Printf(TEXT("%d월 %d일"), Day.month, Day.day), 11, KbuDim)]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(4, 0)[Words];
	if (bFull && N.player.IsValid())
	{
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Press(TEXT("선수"), [this, Id = N.player] { OpenPlayer(Id); }, false, 10)];
	}
	if (bFull && N.game.IsValid())
	{
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[Press(TEXT("경기 보기"), [this, Id = N.game] { Session->OpenPast(Id); }, false, 10)];
	}
	return Box;
}

TSharedRef<SWidget> SKbuUi::NewsPage()
{
	using kbu::universe::NewsKind;
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Desk = F->Desk();
	const TeamId Our = F->Team();
	const FString Key = FString::Printf(TEXT("news%d-%d"), NewsScope, NewsTopic); // 경기를 보고 돌아와도 보던 자리
	TSharedRef<SScrollBox> Feed = SNew(SScrollBox).OnUserScrolled_Lambda([this, Key](float Offset) { Scrolls.Add(Key, Offset); });
	int32 Shown = 0;
	bool bMore = false;
	const auto& Items = Desk.Items();
	for (auto It = Items.rbegin(); It != Items.rend(); ++It)
	{
		const bool bOurs = std::find(It->teams.begin(), It->teams.end(), Our) != It->teams.end();
		const bool bPass = NewsScope == 0 ? bOurs || (It->teams.empty() && It->weight >= 2) : NewsScope == 2 || It->weight >= 2;
		if (!bPass || (NewsTopic > 0 && static_cast<int32>(It->kind) != NewsTopic - 1))
		{
			continue;
		}
		if (Shown == NewsCount)
		{
			bMore = true;
			break;
		}
		Feed->AddSlot().Padding(0, 0, 8, 0)[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(1, 1, 1, Shown % 2 == 0 ? 0.0f : 0.018f)).Padding(FMargin(4, 7))[NewsLine(*It, true)]];
		++Shown;
	}
	if (Shown == 0)
	{
		Feed->AddSlot()[Text(TEXT("해당하는 소식이 아직 없습니다"), 13, KbuDim)];
	}
	if (bMore)
	{
		Feed->AddSlot().HAlign(HAlign_Center).Padding(0, 10)[Press(TEXT("이전 소식 더 보기"), [this] { NewsCount += 100; Session->Touch(); })];
	}
	if (const float* Kept = Scrolls.Find(Key))
	{
		Feed->SetScrollOffset(*Kept);
	}

	TArray<FRow> Near;
	for (const auto& C : Desk.Chases(W, Our))
	{
		FRow R;
		const int32 Left = C.goal - C.value;
		const bool bOuts = C.stat == kbu::universe::RecordStat::Outs;
		R.Cells = {KbuToFString(W.Pack().GetPlayer(C.player).nameKo), KbuToFString(C.note.empty() ? "통산 " + kbu::universe::RecordText(C.stat, C.goal) : C.note + " 넘기"), bOuts ? FString::Printf(TEXT("%d.%d이닝"), Left / 3, Left % 3) : FString::FromInt(Left)};
		if (!C.note.empty())
		{
			R.Cells[1] += TEXT(" (") + KbuToFString(std::string(kbu::universe::RecordStatKo(C.stat))) + TEXT(")");
			R.Color = KbuGold;
		}
		R.Click = [this, Id = C.player] { OpenPlayer(Id); };
		Near.Add(MoveTemp(R));
	}
	auto Pick = [this](int32& Field) { return [this, &Field](int32 I) { Field = I; NewsCount = 60; Session->Touch(); }; };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("범위"), {TEXT("우리 구단"), TEXT("리그 주요 소식"), TEXT("리그 전체")}, NewsScope, Pick(NewsScope))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("종류"), {TEXT("모두"), TEXT("경기·기록"), TEXT("순위·연승"), TEXT("이적·계약"), TEXT("부상·군대"), TEXT("시상·대표팀")}, NewsTopic, Pick(NewsTopic))]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.66f).Padding(0, 0, 12, 0)[Card(Feed)]
			+ SHorizontalBox::Slot().FillWidth(0.34f)[Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[Text(TEXT("곧 달성할 기록"), 13, KbuGold, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("우리 선수의 통산 기록. 운영 전 실제 기록을 더한 값입니다"), 11, KbuDim)]
				+ SVerticalBox::Slot().FillHeight(1.0f)[Near.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("가까운 기록이 없습니다"), 12, KbuDim)) : Table({{TEXT("선수"), 100}, {TEXT("기록"), 250}, {TEXT("남은 수"), 90}}, Near)])]];
}

TSharedRef<SWidget> SKbuUi::Roster()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto& Report = F->Report();
	const bool bAi = W.AiHandles(F->Team(), 0);
	std::vector<PlayerId> List = W.OrgPlayers(F->Team());
	std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B)
		{
			const bool PA = W.Pack().GetPlayer(A).CanPitch();
			const bool PB = W.Pack().GetPlayer(B).CanPitch();
			return PA != PB ? PA : W.Overall(A) > W.Overall(B);
		});
	TArray<FRow> Rows;
	int32 Registered = 0;
	for (const PlayerId Id : List)
	{
		const auto& P = St.people[Id.value];
		Registered += P.registered ? 1 : 0;
		const bool bFutures = !P.registered && P.status == kbu::universe::PlayerStatus::Active;
		if ((RosterFilter == 0 && !P.registered) || (RosterFilter == 1 && !bFutures))
		{
			continue;
		}
		const auto& Pl = W.Pack().GetPlayer(Id);
		FString State = P.registered ? TEXT("1군") : KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
		State += P.developmental ? TEXT(" 육성") : TEXT("");
		State += P.injury.Active(St.date) ? TEXT(" 부상 ~") + KbuToFString(P.injury.until.ToString()) : FString();
		State += Pl.origin != kbu::domain::Origin::Domestic ? TEXT(" 외국인") : TEXT("");
		FString Stat = TEXT("-");
		if (const auto* R = Report.Find(Id))
		{
			if (Pl.CanPitch() && R->pit.bf > 0)
			{
				Stat = FString::Printf(TEXT("%d경기 %s이닝 %d승 %d패 %d세 %.2f"), R->pit.g, *KbuToFString(R->pit.IpText()), R->pit.w, R->pit.l, R->pit.sv, R->pit.Era());
			}
			else if (R->bat.pa > 0)
			{
				Stat = FString::Printf(TEXT("%d경기 %.3f %d홈런 %d타점 OPS %.3f"), R->bat.g, R->bat.Avg(), R->bat.hr, R->bat.rbi, R->bat.Ops());
			}
		}
		FRow Row;
		Row.Cells = {FString::FromInt(P.uniform), KbuToFString(Pl.nameKo),
			Pl.CanPitch() ? (Pl.Pit(kbu::domain::PitAttr::Sta) >= 55 ? TEXT("선발") : TEXT("불펜")) : PosKo[kbu::domain::PositionIndex(Pl.primaryPosition)],
			FString::FromInt(W.Age(Id, St.year)), FString::FromInt(W.Overall(Id)), State, Stat};
		Row.Click = [this, Id] { OpenPlayer(Id); };
		Row.Color = P.injury.Active(St.date) ? KbuBad : KbuInk;
		if (!bAi && (P.registered || (bFutures && !P.developmental)))
		{
			Row.Button = P.registered ? TEXT("말소") : TEXT("1군 등록");
			Row.Run = [this, F, Key = Pl.sourceId, bOff = P.registered] { Say(F->Command(bOff ? "deregister" : "register", {Key})); };
		}
		Rows.Add(MoveTemp(Row));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Choice(FString::Printf(TEXT("1군 %d / 전체 %d"), Registered, static_cast<int32>(List.size())), {TEXT("1군"), TEXT("퓨처스·육성"), TEXT("전체")}, RosterFilter,
				[this](int32 I) { RosterFilter = I; Session->Touch(); })]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0)[Text(bAi ? TEXT("로스터는 AI 가 맡고 있습니다. 직접 하려면 홈에서 바꾸세요") : TEXT(""), 11, KbuGold)]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Table({{TEXT("번호"), 50}, {TEXT("이름"), 130}, {TEXT("포지션"), 60}, {TEXT("나이"), 50}, {TEXT("OVR"), 50}, {TEXT("상태"), 210}, {TEXT("올해 기록"), 330}}, Rows))];
}

void SKbuUi::LoadLineup()
{
	if (bLineupLoaded)
	{
		return;
	}
	bLineupLoaded = true;
	const auto& W = World();
	const TeamId Team = Session->Franchise()->Team();
	const auto* U = W.User(Team);
	Order = {};
	Rotation = {};
	Positions = {7, 4, 9, 3, 10, 8, 5, 2, 6};
	if (!U)
	{
		return;
	}
	for (std::size_t K = 0; K < U->rotation.size() && K < 5; ++K)
	{
		Rotation[K] = U->rotation[K];
	}
	if (U->lineupSet)
	{
		for (int32 K = 0; K < 9; ++K)
		{
			Order[K] = U->lineupOrder[K];
			Positions[K] = static_cast<int32>(U->lineupPositions[K]);
		}
		return;
	}
	// 마지막 우리 경기의 라인업에서 시작한다
	const kbu::universe::GameRecord* Last = nullptr;
	for (const auto& G : W.State().games)
	{
		Last = G.away == Team || G.home == Team ? &G : Last;
	}
	if (const auto Events = Last ? W.GameEvents(*Last) : kbu::Result<std::vector<GameEvent>>(std::vector<GameEvent>()); Events)
	{
		for (const GameEvent& E : Events.Value())
		{
			if (E.type == EventType::LineupSet)
			{
				const auto& D = std::get<LineupData>(E.data);
				for (int32 K = 0; K < 9 && (D.team == kAway) == (Last->away == Team); ++K)
				{
					Order[K] = D.order[K];
					Positions[K] = static_cast<int32>(D.positions[K]);
				}
			}
		}
	}
	if (!Last) // 아직 경기가 없으면 자리마다 가장 나은 선수로 시작한다
	{
		const bool bDh = W.TopRules().game.designatedHitter;
		std::vector<PlayerId> Free;
		for (const PlayerId Id : W.OrgPlayers(Team))
		{
			const auto& P = W.State().people[Id.value];
			if (P.registered && !W.Pack().GetPlayer(Id).CanPitch() && !P.injury.Active(W.State().date))
			{
				Free.push_back(Id);
			}
		}
		for (const int32 Spot : {2, 6, 8, 4, 5, 9, 7, 3, 10}) // 포수·유격수처럼 사람이 적은 자리부터
		{
			const auto Where = std::find(Positions.begin(), Positions.end(), bDh || Spot != 10 ? Spot : 1);
			PlayerId Best;
			double Top = -1.0;
			for (const PlayerId Id : Free)
			{
				const int32 Skill = Spot == 10 ? 60 : W.Pack().GetPlayer(Id).PositionSkill(static_cast<kbu::domain::Position>(Spot));
				const double Value = W.Overall(Id) + Skill * 0.3;
				if (Skill > 0 && Value > Top)
				{
					Top = Value;
					Best = Id;
				}
			}
			if (Best.IsValid() && Where != Positions.end())
			{
				Order[Where - Positions.begin()] = Best;
				Free.erase(std::find(Free.begin(), Free.end(), Best));
			}
		}
	}
}

TSharedRef<SWidget> SKbuUi::Lineup()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	if (W.AiHandles(F->Team(), 3))
	{
		return Card(Text(TEXT("경기 운영을 AI 가 맡고 있습니다. 라인업을 직접 짜려면 홈에서 '경기 운영'을 '내가'로 바꾸세요"), 13, KbuGold));
	}
	LoadLineup();
	const auto* U = W.User(F->Team());
	auto Label = [&W](PlayerId Id) { return Id.IsValid() ? FString::Printf(TEXT("%s  (%d)"), *KbuToFString(W.Pack().GetPlayer(Id).nameKo), W.Overall(Id)) : FString(TEXT("비어 있음")); };
	const bool bDh = W.TopRules().game.designatedHitter;

	TSharedRef<SVerticalBox> Slots = SNew(SVerticalBox);
	Slots->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(U && U->lineupSet ? TEXT("타순: 내가 정함") : TEXT("타순: AI 가 정함 (아래를 고치고 적용하면 바뀝니다)"), 12, KbuDim)];
	for (int32 K = 0; K < 9; ++K)
	{
		Slots->AddSlot().AutoHeight().Padding(0, 2)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(40)[Text(FString::Printf(TEXT("%d번"), K + 1), 12, KbuDim)]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[SNew(SBox).WidthOverride(66)[Press(PosKo[Positions[K] - 1], [this, K, bDh]
				{
					do
					{
						Positions[K] = Positions[K] % 10 + 1;
					} while (Positions[K] == (bDh ? 1 : 10));
					Session->Touch();
				})]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Press(Positions[K] == 1 ? TEXT("선발 투수") : Label(Order[K]), [this, K] { EditSlot = K; Session->Touch(); }, EditSlot == K)]];
	}
	Slots->AddSlot().AutoHeight().Padding(0, 8)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("타순 적용"), [this, F]
			{
				std::vector<std::string> Args;
				for (int32 K = 0; K < 9; ++K)
				{
					const auto P = static_cast<kbu::domain::Position>(Positions[K]);
					const std::string Key(kbu::domain::kPositionKeys[kbu::domain::PositionIndex(P)]);
					Args.push_back(P == kbu::domain::Position::Pitcher ? "-:P" : (Order[K].IsValid() ? World().Pack().GetPlayer(Order[K]).sourceId : std::string("?")) + ":" + Key);
				}
				Session->Message = F->Command("lineup", Args); // 실패하면 고치던 내용을 남긴다
				Session->Touch();
			}, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[Press(TEXT("AI 에게 맡기기"), [this, F] { Say(F->Command("lineup", {"ai"})); })]];
	Slots->AddSlot().AutoHeight().Padding(0, 14, 0, 6)[Text(U && !U->rotation.empty() ? TEXT("선발 로테이션: 내가 정함") : TEXT("선발 로테이션: AI 가 정함"), 12, KbuDim)];
	for (int32 K = 0; K < 5; ++K)
	{
		Slots->AddSlot().AutoHeight().Padding(0, 2)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110)[Text(FString::Printf(TEXT("%d선발"), K + 1), 12, KbuDim)]]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Press(Label(Rotation[K]), [this, K] { EditSlot = 9 + K; Session->Touch(); }, EditSlot == 9 + K)]];
	}
	Slots->AddSlot().AutoHeight().Padding(0, 8)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("로테이션 적용"), [this, F]
			{
				std::vector<std::string> Args;
				for (const PlayerId Id : Rotation)
				{
					if (Id.IsValid())
					{
						Args.push_back(World().Pack().GetPlayer(Id).sourceId);
					}
				}
				Session->Message = F->Command("rotation", Args.empty() ? std::vector<std::string>{"ai"} : Args);
				Session->Touch();
			}, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[Press(TEXT("AI 에게 맡기기"), [this, F] { Say(F->Command("rotation", {"ai"})); })]];

	// 오른쪽: 고른 자리에 넣을 선수
	const bool bPitcher = EditSlot >= 9;
	std::vector<PlayerId> List;
	for (const PlayerId Id : W.OrgPlayers(F->Team()))
	{
		if (W.State().people[Id.value].registered && W.Pack().GetPlayer(Id).CanPitch() == bPitcher)
		{
			List.push_back(Id);
		}
	}
	std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return W.Overall(A) > W.Overall(B); });
	TArray<FRow> Rows;
	for (const PlayerId Id : List)
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		const auto& P = W.State().people[Id.value];
		FRow R;
		const auto Spot = static_cast<kbu::domain::Position>(bPitcher ? 1 : Positions[EditSlot]);
		const int32 Skill = Pl.PositionSkill(Spot == kbu::domain::Position::DesignatedHitter ? Pl.primaryPosition : Spot);
		R.Cells = {KbuToFString(Pl.nameKo), FString::FromInt(W.Overall(Id)),
			bPitcher ? FString::Printf(TEXT("체력 %d, 피로 %d"), Pl.Pit(kbu::domain::PitAttr::Sta), P.fatigue)
					 : FString::Printf(TEXT("%s, %s"), PosKo[kbu::domain::PositionIndex(Pl.primaryPosition)], Skill == 0 ? TEXT("이 자리 불가") : *FString::Printf(TEXT("수비 %d"), Skill)),
			P.injury.Active(W.State().date) ? TEXT("부상") : TEXT("")};
		R.Color = !bPitcher && Skill == 0 ? KbuDim : KbuInk;
		R.bMark = bPitcher ? std::find(Rotation.begin(), Rotation.end(), Id) != Rotation.end() : std::find(Order.begin(), Order.end(), Id) != Order.end();
		R.Click = [this, Id, bPitcher]
		{
			if (bPitcher)
			{
				const PlayerId Old = Rotation[EditSlot - 9];
				std::replace(Rotation.begin(), Rotation.end(), Id, Old); // 이미 있으면 자리를 맞바꾼다
				Rotation[EditSlot - 9] = Id;
			}
			else
			{
				const PlayerId Old = Order[EditSlot];
				std::replace(Order.begin(), Order.end(), Id, Old);
				Order[EditSlot] = Id;
			}
			Session->Touch();
		};
		Rows.Add(MoveTemp(R));
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 12, 0)[Card(SNew(SScrollBox) + SScrollBox::Slot()[Slots])]
		+ SHorizontalBox::Slot().FillWidth(0.5f)[Card(Table({{TEXT("선수"), 120}, {TEXT("OVR"), 50}, {TEXT("포지션"), 180}, {TEXT(""), 80}}, Rows))];
}

TSharedRef<SWidget> SKbuUi::Schedule()
{
	const auto& W = World();
	const std::vector<TeamId> Clubs = W.Pack().TopTeams();
	const int32 Mine_ = static_cast<int32>(std::find(Clubs.begin(), Clubs.end(), Session->Franchise()->Team()) - Clubs.begin());
	const int32 Shown = ScheduleTeam >= 0 && ScheduleTeam < static_cast<int32>(Clubs.size()) ? ScheduleTeam : Mine_;
	const TeamId Team = Clubs[Shown];
	TArray<FString> ClubNames;
	for (const TeamId T : Clubs)
	{
		ClubNames.Add(KbuToFString(W.Pack().GetTeam(T).shortName));
	}
	std::vector<const kbu::league::ScheduledGame*> List;
	if (const auto* Season = W.Season(0))
	{
		for (const auto& G : Season->schedule)
		{
			if (G.away == Team || G.home == Team)
			{
				List.push_back(&G);
			}
		}
	}
	std::sort(List.begin(), List.end(), [](auto* A, auto* B) { return A->date < B->date || (A->date == B->date && A->id < B->id); });
	std::map<uint32, const kbu::universe::GameRecord*> Results;
	for (const auto& R : W.State().games)
	{
		Results[R.id.value] = &R;
	}
	TArray<FRow> Rows;
	int32 Today = -1;
	for (const auto* G : List)
	{
		const bool bHome = G->home == Team;
		FRow R;
		FString Outcome = G->status == kbu::league::GameStatus::Postponed ? TEXT("우천 취소") : TEXT("예정");
		R.Color = KbuDim;
		if (const auto It = Results.find(G->id.value); It != Results.end())
		{
			const auto& Game = *It->second;
			const int32 Mine = bHome ? Game.homeRuns : Game.awayRuns;
			const int32 Theirs = bHome ? Game.awayRuns : Game.homeRuns;
			Outcome = FString::Printf(TEXT("%s %d:%d"), Game.tie ? TEXT("무") : Mine > Theirs ? TEXT("승") : TEXT("패"), Mine, Theirs);
			R.Color = Game.tie ? KbuInk : Mine > Theirs ? KbuGood : KbuBad;
			R.Button = TEXT("경기 보기");
			R.Run = [this, Id = Game.id] { Session->OpenPast(Id); };
		}
		else if (Today < 0)
		{
			Today = Rows.Num();
			R.bMark = true;
			R.Color = KbuInk;
		}
		R.Cells = {KbuToFString(G->date.ToString()), bHome ? TEXT("홈") : TEXT("원정"), TeamName(bHome ? G->away : G->home),
			G->type == kbu::league::GameType::Postseason ? KbuToFString(G->roundId) : G->type == kbu::league::GameType::Tiebreak ? TEXT("순위결정전") : TEXT("정규"), Outcome,
			G->doubleheader > 0 ? FString::Printf(TEXT("더블헤더 %d차전"), G->doubleheader) : FString()};
		Rows.Add(MoveTemp(R));
	}
	const FString Key = FString::Printf(TEXT("schedule%d"), Shown); // 경기를 보고 돌아와도 보던 자리
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("구단"), ClubNames, Shown, [this](int32 I) { ScheduleTeam = I; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("끝난 경기는 '경기 보기'로 기록지와 문자 중계, 주요 장면을 다시 볼 수 있습니다"), 12, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("날짜"), 120}, {TEXT(""), 60}, {TEXT("상대"), 160}, {TEXT("구분"), 120}, {TEXT("결과"), 120}, {TEXT("비고"), 140}}, Rows, Scrolls.Contains(Key) ? -1.0f : static_cast<float>(Today), Key)])];
}

bool SKbuUi::Ours(TeamId T) const
{
	const TeamId Mine = Session->Franchise()->Team();
	return T.IsValid() && (T == Mine || World().Pack().GetTeam(T).parent == Mine);
}

TSharedRef<SWidget> SKbuUi::YearBar()
{
	const auto& St = World().State();
	std::set<int32> Years = {St.year};
	for (const auto& A : St.archives)
	{
		if (A.league == StatLeague)
		{
			Years.insert(A.year);
		}
	}
	if (!Years.count(StatYear))
	{
		StatYear = St.year;
	}
	auto It = Years.find(StatYear);
	const int32 Before = It == Years.begin() ? 0 : *std::prev(It);
	const int32 After = std::next(It) == Years.end() ? 0 : *std::next(It);
	auto Step = [this](const TCHAR* Label, int32 Year) -> TSharedRef<SWidget>
	{
		return Year > 0 ? Press(Label, [this, Year] { StatYear = Year; Session->Touch(); }, false, 11) : StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(76));
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Choice(TEXT("리그"), {TEXT("1군"), TEXT("퓨처스")}, StatLeague, [this](int32 I) { StatLeague = I; Session->Touch(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(40, 2, 0, 2)[Step(TEXT("◀ 지난해"), Before)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0)[Text(FString::Printf(TEXT("%d 시즌"), StatYear), 14, KbuGold, true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 2)[Step(TEXT("다음 해 ▶"), After)];
}

TSharedRef<SWidget> SKbuUi::Standings()
{
	const TSharedRef<SWidget> Bar = YearBar();
	const auto& W = World();
	const auto& St = W.State();
	const auto& League = W.Pack().leagues[StatLeague];
	const kbu::universe::SeasonArchive* Old = nullptr;
	for (const auto& A : St.archives)
	{
		Old = A.year == StatYear && A.league == StatLeague ? &A : Old;
	}
	const std::vector<kbu::league::StandingRow> All = Old ? Old->standings : W.Standings(StatLeague);
	const auto* Season = W.Season(StatLeague);
	const std::vector<kbu::league::SeriesState> Series = Old ? Old->series : Season ? Season->series : std::vector<kbu::league::SeriesState>();
	// 지구가 있으면(퓨처스 북부·남부) 지구마다 순위와 게임차를 따로 낸다
	auto Group = [&](const std::vector<TeamId>* Teams)
	{
		TArray<FRow> Rows;
		const kbu::league::StandingRow* First = nullptr;
		const kbu::league::StandingRow* Prev = nullptr;
		int32 Rank = 0;
		for (const auto& R : All)
		{
			if (Teams && std::find(Teams->begin(), Teams->end(), R.team) == Teams->end())
			{
				continue;
			}
			First = First ? First : &R;
			Rank = Prev && Prev->pct == R.pct ? Rank : Rows.Num() + 1;
			Prev = &R;
			const double Behind = Teams ? ((First->wins - R.wins) + (R.losses - First->losses)) / 2.0 : R.gamesBehind;
			FRow Row;
			Row.Cells = {FString::FromInt(Teams ? Rank : R.displayRank), TeamName(R.team), FString::FromInt(R.Games()), FString::FromInt(R.wins), FString::FromInt(R.losses), FString::FromInt(R.ties),
				FString::Printf(TEXT("%.3f"), R.pct), FString::Printf(TEXT("%.1f"), Behind), KbuToFString(R.streak)};
			auto Wlt = [](int32 Win, int32 Loss, int32 Tie) { return FString::Printf(TEXT("%d-%d-%d"), Win, Tie, Loss); };
			Row.Cells.Add(Wlt(R.last10W, R.last10L, R.last10T));
			if (!Teams)
			{
				const bool bRunning = !Old && Season && Season->phase == kbu::universe::Phase::Regular && R.Games() > 0;
				const FString Race = !bRunning ? FString() : R.magicNumber == 0 ? FString(TEXT("1위 확정")) : R.magicNumber > 0 ? FString::Printf(TEXT("1위까지 %d"), R.magicNumber)
					: R.tragicNumber == 0 ? FString(TEXT("가을야구 탈락")) : R.tragicNumber > 0 ? FString::Printf(TEXT("탈락까지 %d"), R.tragicNumber) : FString();
				Row.Cells.Append({Wlt(R.homeW, R.homeL, R.homeT), Wlt(R.awayW, R.awayL, R.awayT), FString::FromInt(R.runsFor), FString::FromInt(R.runsAgainst), FString::Printf(TEXT("%+d"), R.runsFor - R.runsAgainst), Race});
			}
			Row.bMark = Ours(R.team);
			Rows.Add(MoveTemp(Row));
		}
		TArray<FColumn> Columns = {{TEXT("순위"), 56}, {TEXT("팀"), 170}, {TEXT("경기"), 56}, {TEXT("승"), 50}, {TEXT("패"), 50}, {TEXT("무"), 50}, {TEXT("승률"), 70}, {TEXT("게임차"), 70}, {TEXT("연속"), 64}, {TEXT("최근 10"), 84}};
		if (!Teams)
		{
			Columns.Append({{TEXT("홈"), 96}, {TEXT("원정"), 96}, {TEXT("득점"), 60}, {TEXT("실점"), 60}, {TEXT("득실차"), 70}, {TEXT("매직·탈락"), 130}});
		}
		return Table(Columns, Rows);
	};
	TSharedRef<SHorizontalBox> Groups = SNew(SHorizontalBox);
	if (League.divisions.empty())
	{
		Groups->AddSlot().FillWidth(1.0f)[Group(nullptr)];
	}
	for (std::size_t I = 0; I < League.divisions.size(); ++I)
	{
		Groups->AddSlot().FillWidth(1.0f).Padding(0, 0, 14, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(I < League.divisionNames.size() ? KbuToFString(League.divisionNames[I]) : FString(), 13, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Group(&League.divisions[I])]];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Bar]
		+ SVerticalBox::Slot().AutoHeight()[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(296)[Groups]]
			+ SVerticalBox::Slot().AutoHeight().Padding(6, 4, 0, 0)[Text(TEXT("최근 10경기와 홈·원정 성적은 승-무-패 순서입니다"), 11, KbuDim)])]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 8, 0, 0)[Bracket(Series, All, StatYear == St.year)];
}

// 아래 라운드부터 차례로 올라가는 계단식 대진표
TSharedRef<SWidget> SKbuUi::Bracket(const std::vector<kbu::league::SeriesState>& Series, const std::vector<kbu::league::StandingRow>& Rows, bool bNow)
{
	using Kind = kbu::domain::BracketSlot::Kind;
	const auto& W = World();
	const auto& League = W.Pack().leagues[StatLeague];
	const auto& Rounds = League.postseason.rounds;
	const bool bGuess = Series.empty(); // 정규시즌 중: 지금 순위대로 채워 보여 준다
	auto RoundName = [&Rounds](const std::string& Id)
	{
		const auto It = std::find_if(Rounds.begin(), Rounds.end(), [&Id](const auto& R) { return R.id == Id; });
		return It == Rounds.end() ? FString() : KbuToFString(It->nameKo);
	};
	auto SlotName = [&](const kbu::domain::BracketSlot& Slot, TeamId& Out) -> FString
	{
		if (Slot.kind == Kind::Winner)
		{
			return RoundName(Slot.roundId) + TEXT(" 승자");
		}
		const std::vector<TeamId>* Part = Slot.kind == Kind::DivisionSeed && static_cast<std::size_t>(Slot.division) < League.divisions.size() ? &League.divisions[Slot.division] : nullptr;
		int32 Left = Slot.seed;
		for (const auto& R : Rows)
		{
			if ((!Part || std::find(Part->begin(), Part->end(), R.team) != Part->end()) && --Left == 0)
			{
				Out = R.team;
			}
		}
		const FString Group = Part && static_cast<std::size_t>(Slot.division) < League.divisionNames.size() ? KbuToFString(League.divisionNames[Slot.division]) + TEXT(" ") : FString();
		return Group + FString::Printf(TEXT("%d위"), Slot.seed);
	};
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	const int32 Count = static_cast<int32>(Rounds.size());
	for (int32 I = 0; I < Count; ++I)
	{
		const auto& Round_ = Rounds[I];
		const kbu::league::SeriesState* S = static_cast<std::size_t>(I) < Series.size() ? &Series[I] : nullptr;
		TeamId Ids[2];
		FString Names[2] = {SlotName(Round_.slotA, Ids[0]), SlotName(Round_.slotB, Ids[1])};
		int32 Wins[2] = {Round_.higherStartWins, 0};
		if (S && S->ready)
		{
			Ids[0] = S->higher;
			Ids[1] = S->lower;
			Wins[0] = S->winsHigher;
			Wins[1] = S->winsLower;
			for (int32 K = 0; K < 2; ++K)
			{
				const int32 Seed = K == 0 ? S->higherSeed : S->lowerSeed;
				Names[K] = Seed > 0 && League.divisions.empty() ? FString::Printf(TEXT("%d위"), Seed) : FString();
			}
		}
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(KbuToFString(Round_.nameKo), 13, KbuGold, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Text(Round_.maxGames == 1 ? FString(TEXT("단판")) : FString::Printf(TEXT("%d승 먼저"), Round_.winsNeeded), 11, KbuDim)]];
		for (int32 K = 0; K < 2; ++K)
		{
			const bool bWon = S && S->done && S->winner == Ids[K];
			const bool bLost = S && S->done && S->winner != Ids[K];
			const bool bKnown = Ids[K].IsValid();
			const FLinearColor Ink = bWon ? KbuGood : bLost || !bKnown || bGuess ? KbuDim : KbuInk;
			TSharedRef<SHorizontalBox> Side_ = SNew(SHorizontalBox);
			Side_->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(5).HeightOverride(22)[SNew(SImage).Image(White()).ColorAndOpacity(bKnown ? TeamColor(Ids[K]) : KbuButton)]];
			if (bKnown)
			{
				Side_->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Badge(Ids[K], 22)];
			}
			Side_->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0)[Text(bKnown ? KbuToFString(W.Pack().GetTeam(Ids[K]).shortName) + (Names[K].IsEmpty() ? FString() : TEXT("  ") + Names[K]) : Names[K], 13, Ink, bWon)];
			Side_->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(S && S->ready ? FString::FromInt(Wins[K]) : FString(), 16, Ink, true)];
			Box->AddSlot().AutoHeight().Padding(0, 2)[Side_];
		}
		// 치른 경기 (올해만): 누르면 그 경기를 본다
		TSharedRef<SWrapBox> Games = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4));
		int32 Played = 0;
		for (const auto& G : W.State().games)
		{
			if (bNow && G.league == StatLeague && G.type == kbu::league::GameType::Postseason && G.roundId == Round_.id)
			{
				++Played;
				Games->AddSlot()[Press(FString::Printf(TEXT("%d차전 %s %d:%d %s"), Played, *KbuToFString(W.Pack().GetTeam(G.away).shortName), G.awayRuns, G.homeRuns, *KbuToFString(W.Pack().GetTeam(G.home).shortName)), [S_ = Session, Id = G.id] { S_->OpenPast(Id); }, false, 10)];
			}
		}
		Box->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Games];
		if (Round_.higherStartWins > 0 && Played == 0)
		{
			Box->AddSlot().AutoHeight()[Text(FString::Printf(TEXT("윗순위가 %d승을 안고 시작"), Round_.higherStartWins), 10, KbuDim)];
		}
		Line->AddSlot().FillWidth(1.0f).VAlign(VAlign_Top).Padding(I == 0 ? 0 : 10, League.divisions.empty() ? (Count - 1 - I) * 18.0f : 0.0f, 0, 0)[Card(Box, KbuButton * 0.55f + FLinearColor(0, 0, 0, 0.6f), FMargin(12, 8))];
	}
	const TeamId Best = kbu::league::Champion(Series);
	const FString Head = Best.IsValid() ? FString::Printf(TEXT("포스트시즌   우승 %s"), *TeamName(Best)) : bGuess ? FString(!Rows.empty() && Rows[0].Games() > 0 ? TEXT("포스트시즌   지금 순위로 끝나면 이렇게 만납니다") : TEXT("포스트시즌   아직 치른 경기가 없어 대진은 방식만 봅니다")) : FString(TEXT("포스트시즌"));
	return Card(SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(0, 0, 0, 6)[Text(Head, 13, Best.IsValid() ? KbuGold : KbuDim, true)]
		+ SScrollBox::Slot()[Line]);
}
TSharedRef<SWidget> SKbuUi::Records()
{
	const TSharedRef<SWidget> Bar = YearBar();
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Report = F->Report(StatYear, StatLeague);
	auto Last = [](const kbu::stats::PlayerReport* R) { return R && !R->teams.empty() ? R->teams.back() : TeamId(); };
	TSharedPtr<SWidget> Page;
	const TSharedRef<SWidget> Kind = Choice(TEXT("기록"), {TEXT("우리 타자"), TEXT("우리 투수"), TEXT("부문별 순위"), TEXT("통산 순위"), TEXT("한 시즌 최고"), TEXT("달성 기록"), TEXT("과거 기록실")}, RecordsKind, [this](int32 I) { RecordsKind = I; RoomPerson = -1; Session->Touch(); });
	if (RecordsKind >= 3) // 연도와 상관없는 기록
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Kind]
			+ SVerticalBox::Slot().FillHeight(1.0f)[RecordsKind == 6 ? (RoomPerson >= 0 ? OldPerson() : YearRoom()) : RecordsKind == 5 ? Milestones() : RankBoards(RecordsKind == 4)];
	}
	if (RecordsKind == 2)
	{
		const TTuple<const char*, const TCHAR*, int32> Kinds[] = {{"avg", TEXT("타율"), 3}, {"hr", TEXT("홈런"), 0}, {"rbi", TEXT("타점"), 0}, {"ops", TEXT("OPS"), 3}, {"sb", TEXT("도루"), 0}, {"war", TEXT("타자 WAR"), 2},
			{"era", TEXT("평균자책"), 2}, {"w", TEXT("승"), 0}, {"sv", TEXT("세이브"), 0}, {"hld", TEXT("홀드"), 0}, {"so_p", TEXT("탈삼진"), 0}, {"war_p", TEXT("투수 WAR"), 2}};
		TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(6);
		int32 I = 0;
		for (const auto& [Key, Name, Digits] : Kinds)
		{
			TArray<FRow> Rows;
			if (const auto Top = kbu::stats::Leaders(Report, W.StatsParams(), Key, 8))
			{
				for (const auto& E : Top.Value())
				{
					const TeamId T = Last(Report.Find(E.player));
					FRow Row;
					Row.Cells = {FString::FromInt(Rows.Num() + 1), KbuToFString(W.Pack().GetPlayer(E.player).nameKo), T.IsValid() ? KbuToFString(W.Pack().GetTeam(T).shortName) : FString(), FString::Printf(TEXT("%.*f"), Digits, E.value)};
					Row.Color = Ours(T) ? KbuGold : KbuInk;
					Row.Click = [this, Id = E.player] { OpenPlayer(Id); };
					Rows.Add(MoveTemp(Row));
				}
			}
			Grid->AddSlot(I % 4, I / 4)[Card(SNew(SBox).WidthOverride(330).HeightOverride(206)[Table({{TEXT(""), 34}, {Name, 124}, {TEXT(""), 84}, {TEXT(""), 64}}, Rows)])];
			++I;
		}
		Page = SNew(SScrollBox) + SScrollBox::Slot()[Grid];
	}
	else
	{
		const bool bBat = RecordsKind == 0;
		std::vector<const kbu::stats::PlayerReport*> List;
		for (const auto& R : Report.players)
		{
			if (Ours(Last(&R)) && (bBat ? R.bat.pa > 0 : R.pit.bf > 0))
			{
				List.push_back(&R);
			}
		}
		std::sort(List.begin(), List.end(), [bBat](auto* A, auto* B) { return bBat ? A->bat.pa > B->bat.pa : A->pit.outs > B->pit.outs; });
		TArray<FRow> Rows;
		auto Num = [](double V, int32 D) { return FString::Printf(TEXT("%.*f"), D, V); };
		for (const auto* R : List)
		{
			FRow Row;
			const FString Name = KbuToFString(W.Pack().GetPlayer(R->player).nameKo);
			const auto& B = R->bat;
			const auto& P = R->pit;
			Row.Cells = bBat ? TArray<FString>{Name, FString::FromInt(B.g), FString::FromInt(B.pa), Num(B.Avg(), 3), Num(B.Obp(), 3), Num(B.Slg(), 3), Num(B.Ops(), 3), FString::FromInt(B.hr), FString::FromInt(B.rbi), FString::FromInt(B.sb), Num(R->wrcPlus, 0), Num(R->batterWar, 2)}
							 : TArray<FString>{Name, FString::FromInt(P.g), FString::FromInt(P.gs), KbuToFString(P.IpText()), FString::FromInt(P.w), FString::FromInt(P.l), FString::FromInt(P.sv), FString::FromInt(P.hld), Num(P.Era(), 2), FString::FromInt(P.so), Num(R->fip, 2), Num(R->pitcherWar, 2)};
			Row.Click = [this, Id = R->player] { OpenPlayer(Id); };
			Rows.Add(MoveTemp(Row));
		}
		TArray<FColumn> Columns = {{TEXT("이름"), 130}};
		for (const TCHAR* C : bBat ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("출루"), TEXT("장타"), TEXT("OPS"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("wRC+"), TEXT("WAR")}
								   : std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("선발"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("FIP"), TEXT("WAR")})
		{
			Columns.Add({C, 76});
		}
		Page = Card(Table(Columns, Rows));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Bar]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Kind]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Page.ToSharedRef()];
}

TSharedRef<SWidget> SKbuUi::RankBoards(bool bSeason)
{
	using kbu::universe::PlayerStatus;
	using kbu::universe::RecordStat;
	const auto& W = World();
	const auto& Desk = Session->Franchise()->Desk();
	const std::vector<RecordStat> Stats = RecordsBoard == 0
		? std::vector<RecordStat>{RecordStat::Hits, RecordStat::HomeRuns, RecordStat::Rbi, RecordStat::Runs, RecordStat::Steals, RecordStat::BatterGames}
		: std::vector<RecordStat>{RecordStat::Wins, RecordStat::Saves, RecordStat::Holds, RecordStat::Strikeouts, RecordStat::Outs, RecordStat::PitcherGames};
	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(6);
	int32 I = 0;
	for (const RecordStat S : Stats)
	{
		if (bSeason && (S == RecordStat::BatterGames || S == RecordStat::PitcherGames || S == RecordStat::Outs))
		{
			continue; // 실제 시즌 최고 자료가 없는 부문
		}
		TArray<FRow> Rows;
		for (const auto& K : bSeason ? Desk.SeasonTop(W, S, 10) : Desk.CareerTop(W, S, 10))
		{
			FRow R;
			FString Where = KbuToFString(K.team);
			R.Color = KbuDim;
			if (K.player.IsValid())
			{
				const auto& P = W.GetPerson(K.player);
				const bool bGone = P.status == PlayerStatus::Retired;
				Where = bGone ? TEXT("은퇴") : P.org.IsValid() ? KbuToFString(W.Pack().GetTeam(P.org).shortName) : KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
				R.Color = bGone ? KbuDim : Ours(P.org) ? KbuGold : KbuInk;
				R.Click = [this, Id = K.player] { OpenPlayer(Id); };
			}
			if (bSeason)
			{
				Where = FString::FromInt(K.year);
			}
			R.Cells = {FString::FromInt(K.rank), KbuToFString(K.name), Where, S == RecordStat::Outs ? FString::Printf(TEXT("%d.%d"), K.value / 3, K.value % 3) : FString::FromInt(K.value)};
			Rows.Add(MoveTemp(R));
		}
		const FString Name = KbuToFString(std::string(kbu::universe::RecordStatKo(S)));
		Grid->AddSlot(I % 3, I / 3)[Card(SNew(SBox).WidthOverride(440).HeightOverride(262)[Table({{TEXT(""), 44}, {Name, 160}, {TEXT(""), 110}, {TEXT(""), 90}}, Rows)])];
		++I;
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("부문"), {TEXT("타자"), TEXT("투수")}, RecordsBoard, [this](int32 N) { RecordsBoard = N; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 8)[Text(bSeason ? TEXT("실제 KBO 한 시즌 최고 기록과 이 세계의 기록을 함께 봅니다. 금색은 지금 우리 선수입니다")
			: TEXT("실제 KBO 통산 기록에 이 세계의 1군 정규시즌 기록을 더했습니다. 금색은 우리 선수, 흐린 글씨는 은퇴 선수입니다"), 11, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot()[Grid]];
}

// 1982년부터 운영 직전 해까지는 실제 기록, 그 뒤는 이 세계의 1군 정규시즌
TSharedRef<SWidget> SKbuUi::YearRoom()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Real = F->RealYears();
	const auto& Book = bRoomArms ? Real.pitchers : Real.batters;
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto D = [](double V, int32 Digits) { return FString::Printf(TEXT("%.*f"), Digits, V); };
	auto Find = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(40, 0, 8, 0)[Text(TEXT("이름으로 찾기"), 12, KbuDim)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170)[SNew(SEditableTextBox).Font(Font(12)).Text(FText::FromString(RoomName)).HintText(FText::FromString(TEXT("이름 쓰고 Enter"))).OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type How)
			{
				if (How == ETextCommit::OnEnter)
				{
					RoomName = T.ToString().TrimStartAndEnd();
					Session->Touch();
				}
			})]];
	if (!RoomName.IsEmpty())
	{
		Find->AddSlot().AutoWidth().Padding(8, 0)[Press(TEXT("연도별로 돌아가기"), [this] { RoomName.Reset(); Session->Touch(); }, false, 11)];
	}
	const TSharedRef<SWidget> Top = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Choice(TEXT("부문"), {TEXT("타자"), TEXT("투수")}, bRoomArms ? 1 : 0, [this](int32 I) { bRoomArms = I == 1; RoomSort = 0; Session->Touch(); })]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Find];

	if (!RoomName.IsEmpty())
	{
		struct FSpan
		{
			int32 First = 0;
			int32 Last = 0;
			TArray<FString> Clubs;
			kbu::universe::CareerLine Sum;
		};
		std::map<uint32, FSpan> Found;
		for (const auto& [Year, List] : Book)
		{
			for (const auto& L : List)
			{
				if (KbuToFString(Real.people[L.person].name).Contains(RoomName))
				{
					FSpan& S = Found[L.person];
					S.First = S.First == 0 ? Year : S.First;
					S.Last = Year;
					S.Clubs.AddUnique(KbuToFString(Real.teams[L.team]));
					S.Sum.bat.Add(L.line.bat);
					S.Sum.pit.Add(L.line.pit);
				}
			}
		}
		TArray<FRow> Rows;
		for (const auto& [Who, S] : Found)
		{
			FRow R;
			const auto& B = S.Sum.bat;
			const auto& P = S.Sum.pit;
			R.Cells = {KbuToFString(Real.people[Who].name), FString::Printf(TEXT("%d~%d"), S.First, S.Last), FString::Join(S.Clubs, TEXT(", "))};
			R.Cells.Append(bRoomArms ? TArray<FString>{N(P.g), KbuToFString(P.IpText()), N(P.w), N(P.l), N(P.sv), N(P.hld), N(P.so), D(P.Era(), 2)} : TArray<FString>{N(B.g), N(B.pa), N(B.h), N(B.hr), N(B.rbi), N(B.sb), N(B.bb), D(B.Avg(), 3)});
			R.Click = [this, Who] { RoomPerson = static_cast<int32>(Who); Session->Touch(); };
			Rows.Add(MoveTemp(R));
		}
		TArray<FColumn> Columns = {{TEXT("이름"), 120}, {TEXT("기간"), 120}, {TEXT("구단"), 330}};
		for (const TCHAR* C : bRoomArms ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("탈삼진"), TEXT("평균자책")} : std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("안타"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("볼넷"), TEXT("타율")})
		{
			Columns.Add({C, 80});
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Top]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(bRoomArms ? TEXT("그 이름으로 던진 기록이 없습니다. 타자로도 찾아보세요") : TEXT("그 이름으로 친 기록이 없습니다. 투수로도 찾아보세요"), 13, KbuDim)) : Table(Columns, Rows))];
	}

	// 연도 고르기: 10년 단위와 그 안의 해
	std::set<int32> Years;
	for (const auto& [Year, List] : Book)
	{
		Years.insert(Year);
	}
	const int32 LastReal = Years.empty() ? 0 : *Years.rbegin();
	for (const auto& A : W.State().archives)
	{
		if (A.league == 0)
		{
			Years.insert(A.year);
		}
	}
	Years.insert(W.State().year);
	if (!Years.count(RoomYear))
	{
		RoomYear = LastReal > 0 ? LastReal : *Years.rbegin();
	}
	TArray<FString> Decades;
	TArray<int32> Starts;
	TArray<FString> Names;
	TArray<int32> Inside;
	for (const int32 Y : Years)
	{
		if (Starts.IsEmpty() || Starts.Last() != Y / 10 * 10)
		{
			Starts.Add(Y / 10 * 10);
			Decades.Add(FString::Printf(TEXT("%d년대"), Y / 10 * 10));
		}
		if (Y / 10 == RoomYear / 10)
		{
			Inside.Add(Y);
			Names.Add(N(Y));
		}
	}
	const TSharedRef<SWidget> Decade = Choice(TEXT("시대"), Decades, Starts.Find(RoomYear / 10 * 10), [this, Starts, Years](int32 I) { RoomYear = *Years.lower_bound(Starts[I]); RoomTeam.Reset(); Session->Touch(); });
	const TSharedRef<SWidget> Pick = Choice(TEXT("연도"), Names, Inside.Find(RoomYear), [this, Inside](int32 I) { RoomYear = Inside[I]; RoomTeam.Reset(); Session->Touch(); });

	struct FLine
	{
		FString Name;
		FString Team;
		kbu::universe::CareerLine Line;
		bool bRuns = true;
		PlayerId Player;
		int32 Person = -1;
	};
	std::vector<FLine> All;
	const auto It = Book.find(RoomYear);
	if (It != Book.end())
	{
		for (const auto& L : It->second)
		{
			All.push_back({KbuToFString(Real.people[L.person].name), KbuToFString(Real.teams[L.team]), L.line, L.runs, Real.people[L.person].player, static_cast<int32>(L.person)});
		}
	}
	else
	{
		for (const auto& R : F->Report(RoomYear, 0).players)
		{
			if (bRoomArms ? R.pit.bf > 0 : R.bat.pa > 0)
			{
				FLine L;
				L.Name = KbuToFString(W.Pack().GetPlayer(R.player).nameKo);
				L.Team = R.teams.empty() ? FString() : KbuToFString(W.Pack().GetTeam(R.teams.back()).shortName);
				L.Line.bat = R.bat;
				L.Line.pit = R.pit;
				L.Player = R.player;
				All.push_back(MoveTemp(L));
			}
		}
	}
	TArray<FString> Clubs;
	int32 Games = 0;
	for (const FLine& L : All)
	{
		Clubs.AddUnique(L.Team);
	}
	for (const auto& L : It != Book.end() ? Real.batters.at(RoomYear) : std::vector<kbu::universe::RealSeasons::Line>())
	{
		Games = FMath::Max(Games, L.line.bat.g);
	}
	if (It == Book.end())
	{
		Games = F->Report(RoomYear, 0).league.teamGames;
	}
	Clubs.Sort();
	Clubs.Insert(TEXT("전체"), 0);
	const int32 Club_ = RoomTeam.IsEmpty() ? 0 : Clubs.Find(RoomTeam);

	// 차례. 비율 기록은 규정타석(팀 경기 x 3.1)·규정이닝(팀 경기 x 1)을 채운 선수만
	using FGet = double (*)(const kbu::universe::CareerLine&);
	const TTuple<const TCHAR*, FGet, bool> BatSorts[] = {{TEXT("타석"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.pa; }, false}, {TEXT("타율"), [](const kbu::universe::CareerLine& L) { return L.bat.Avg(); }, true},
		{TEXT("안타"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.h; }, false}, {TEXT("홈런"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.hr; }, false}, {TEXT("타점"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.rbi; }, false},
		{TEXT("도루"), [](const kbu::universe::CareerLine& L) -> double { return L.bat.sb; }, false}, {TEXT("장타율"), [](const kbu::universe::CareerLine& L) { return L.bat.Slg(); }, true}};
	const TTuple<const TCHAR*, FGet, bool> PitSorts[] = {{TEXT("이닝"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.outs; }, false}, {TEXT("평균자책"), [](const kbu::universe::CareerLine& L) { return -L.pit.Era(); }, true},
		{TEXT("승"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.w; }, false}, {TEXT("세이브"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.sv; }, false}, {TEXT("홀드"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.hld; }, false},
		{TEXT("탈삼진"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.so; }, false}, {TEXT("경기"), [](const kbu::universe::CareerLine& L) -> double { return L.pit.g; }, false}};
	TArray<FString> Sorts;
	for (int32 I = 0; I < 7; ++I)
	{
		Sorts.Add(bRoomArms ? PitSorts[I].Get<0>() : BatSorts[I].Get<0>());
	}
	const auto& Sort = bRoomArms ? PitSorts[RoomSort] : BatSorts[RoomSort];
	const FGet Value = Sort.Get<1>();
	All.erase(std::remove_if(All.begin(), All.end(), [&](const FLine& L)
		{
			const bool bShort = bRoomArms ? L.Line.pit.outs < Games * 3 : L.Line.bat.pa < static_cast<int32>(Games * 3.1);
			return (Club_ > 0 && L.Team != RoomTeam) || (Sort.Get<2>() && bShort);
		}), All.end());
	std::stable_sort(All.begin(), All.end(), [Value](const FLine& A, const FLine& B) { return Value(A.Line) > Value(B.Line); });
	TArray<FRow> Rows;
	for (const FLine& L : All)
	{
		const auto& B = L.Line.bat;
		const auto& P = L.Line.pit;
		FRow R;
		R.Cells = {N(Rows.Num() + 1), L.Name, L.Team};
		R.Cells.Append(bRoomArms ? TArray<FString>{N(P.g), KbuToFString(P.IpText()), N(P.w), N(P.l), N(P.sv), N(P.hld), N(P.cg), P.outs > 0 ? D(P.Era(), 2) : TEXT("-"), N(P.so), N(P.bb + P.ibb), N(P.h), N(P.hr), P.outs > 0 ? D((P.h + P.bb + P.ibb) * 3.0 / P.outs, 2) : TEXT("-")}
								 : TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.d2), N(B.d3), N(B.hr), N(B.rbi), L.bRuns ? N(B.r) : TEXT("-"), N(B.sb), N(B.bb + B.ibb), N(B.so), L.bRuns ? D(B.Obp(), 3) : TEXT("-"), D(B.Slg(), 3)});
		if (L.Player.IsValid() && Ours(W.GetPerson(L.Player).org))
		{
			R.Color = KbuGold;
		}
		R.Click = [this, Id = L.Player, Who = L.Person]
		{
			if (Id.IsValid())
			{
				OpenPlayer(Id);
				return;
			}
			RoomPerson = Who;
			Session->Touch();
		};
		Rows.Add(MoveTemp(R));
	}
	TArray<FColumn> Columns = {{TEXT(""), 44}, {TEXT("이름"), 130}, {TEXT("구단"), 90}};
	for (const TCHAR* C : bRoomArms ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("완투"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("볼넷"), TEXT("피안타"), TEXT("피홈런"), TEXT("WHIP")}
									: std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("안타"), TEXT("2루타"), TEXT("3루타"), TEXT("홈런"), TEXT("타점"), TEXT("득점"), TEXT("도루"), TEXT("볼넷"), TEXT("삼진"), TEXT("출루율"), TEXT("장타율")})
	{
		Columns.Add({C, 74});
	}
	const FString Key = FString::Printf(TEXT("room%d-%d-%d-%d"), RoomYear, bRoomArms ? 1 : 0, RoomSort, Club_);
	FString Note = FString::Printf(TEXT("%d 정규시즌 1군 %d명 (%s). 이름을 누르면 그 선수의 모든 해가 나옵니다"), RoomYear, Rows.Num(), It != Book.end() ? TEXT("실제 기록") : TEXT("이 세계의 기록"));
	if (Sort.Get<2>())
	{
		Note += bRoomArms ? TEXT(". 규정이닝을 채운 선수만") : TEXT(". 규정타석을 채운 선수만");
	}
	if (!bRoomArms && It != Book.end() && !It->second.empty() && !It->second.front().runs)
	{
		Note += TEXT(". 득점과 출루율은 2002년부터 있습니다");
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Top]
		+ SVerticalBox::Slot().AutoHeight()[Decade]
		+ SVerticalBox::Slot().AutoHeight()[Pick]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("구단"), Clubs, Club_, [this, Clubs](int32 I) { RoomTeam = I == 0 ? FString() : Clubs[I]; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("차례"), Sorts, RoomSort, [this](int32 I) { RoomSort = I; Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 8)[Text(Note, 11, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Table(Columns, Rows, -1.0f, Key))];
}

TSharedRef<SWidget> SKbuUi::OldPerson()
{
	const auto& Real = Session->Franchise()->RealYears();
	const auto& Who = Real.people[RoomPerson];
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto D = [](double V, int32 Digits) { return FString::Printf(TEXT("%.*f"), Digits, V); };
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(KbuToFString(Who.name), 22, KbuInk, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0)[Text(TEXT("실제 KBO 1군 정규시즌 기록"), 12, KbuDim)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Press(TEXT("기록실로 돌아가기"), [this] { RoomPerson = -1; Session->Touch(); }, true, 11)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Who.player.IsValid() ? Press(TEXT("선수 화면"), [this, Id = Who.player] { RoomPerson = -1; OpenPlayer(Id); }, false, 11) : StaticCastSharedRef<SWidget>(SNew(SBox))]];
	for (const bool bArm : {false, true})
	{
		const auto Lines = Real.Of(static_cast<uint32>(RoomPerson), bArm);
		if (Lines.empty() || (!bArm && Real.Of(static_cast<uint32>(RoomPerson), true).size() > Lines.size()))
		{
			continue; // 투수가 잠깐 타석에 선 기록은 뺀다
		}
		TArray<FRow> Rows;
		kbu::universe::CareerLine Sum;
		bool bAllRuns = true;
		auto Cells = [&](const kbu::universe::CareerLine& L, bool bRuns) -> TArray<FString>
		{
			const auto& B = L.bat;
			const auto& P = L.pit;
			return bArm ? TArray<FString>{N(P.g), KbuToFString(P.IpText()), N(P.w), N(P.l), N(P.sv), N(P.hld), N(P.cg), P.outs > 0 ? D(P.Era(), 2) : TEXT("-"), N(P.so), N(P.bb), N(P.h), N(P.hr), P.outs > 0 ? D((P.h + P.bb) * 3.0 / P.outs, 2) : TEXT("-")}
						: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.d2), N(B.d3), N(B.hr), N(B.rbi), bRuns ? N(B.r) : TEXT("-"), N(B.sb), N(B.bb), N(B.so), bRuns ? D(B.Obp(), 3) : TEXT("-"), D(B.Slg(), 3)};
		};
		for (const auto& L : Lines)
		{
			FRow R;
			R.Cells = {N(L.year), KbuToFString(Real.teams[L.team])};
			R.Cells.Append(Cells(L.line, L.runs));
			Rows.Add(MoveTemp(R));
			Sum.bat.Add(L.line.bat);
			Sum.pit.Add(L.line.pit);
			bAllRuns = bAllRuns && L.runs;
		}
		FRow Total;
		Total.Cells = {TEXT("통산"), FString::Printf(TEXT("%d시즌"), static_cast<int32>(Lines.size()))};
		Total.Cells.Append(Cells(Sum, bAllRuns));
		Total.Color = KbuGold;
		Rows.Add(MoveTemp(Total));
		TArray<FColumn> Columns = {{TEXT("연도"), 70}, {TEXT("구단"), 90}};
		for (const TCHAR* C : bArm ? std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("완투"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("볼넷"), TEXT("피안타"), TEXT("피홈런"), TEXT("WHIP")}
								   : std::initializer_list<const TCHAR*>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("안타"), TEXT("2루타"), TEXT("3루타"), TEXT("홈런"), TEXT("타점"), TEXT("득점"), TEXT("도루"), TEXT("볼넷"), TEXT("삼진"), TEXT("출루율"), TEXT("장타율")})
		{
			Columns.Add({C, 76});
		}
		Box->AddSlot().FillHeight(1.0f).Padding(0, 0, 0, 8)[Card(Table(Columns, Rows))];
	}
	return Box;
}

TSharedRef<SWidget> SKbuUi::Milestones()
{
	const auto& W = World();
	const auto& List = Session->Franchise()->Desk().Achievements();
	TArray<FRow> Rows;
	for (auto It = List.rbegin(); It != List.rend() && Rows.Num() < 400; ++It)
	{
		if (!bAllMilestones && !Ours(It->team))
		{
			continue;
		}
		FRow R;
		R.Cells = {It->date.Days() > 0 ? KbuToFString(It->date.ToString()) : FString::Printf(TEXT("%d 시즌"), It->year), KbuToFString(W.Pack().GetTeam(It->team).shortName), KbuToFString(W.Pack().GetPlayer(It->player).nameKo),
			TEXT("통산 ") + KbuToFString(kbu::universe::RecordText(It->stat, It->value))};
		R.Color = bAllMilestones && Ours(It->team) ? KbuGold : KbuInk;
		R.Click = [this, Id = It->player] { OpenPlayer(Id); };
		Rows.Add(MoveTemp(R));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("구단"), {TEXT("우리 구단"), TEXT("리그 전체")}, bAllMilestones ? 1 : 0, [this](int32 I) { bAllMilestones = I == 1; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Rows.IsEmpty() ? StaticCastSharedRef<SWidget>(Text(TEXT("구단 운영을 시작한 뒤 달성한 통산 기록이 아직 없습니다"), 13, KbuDim))
			: Table({{TEXT("날짜"), 130}, {TEXT("구단"), 100}, {TEXT("선수"), 130}, {TEXT("달성한 기록"), 260}}, Rows))];
}

// ---------------------------------------------------------------- 선수 찾기

TSharedRef<SWidget> SKbuUi::Search()
{
	const auto Teams = World().Pack().TopTeams();
	TArray<FString> Clubs = {TEXT("전체")};
	for (const TeamId T : Teams)
	{
		Clubs.Add(KbuToFString(World().Pack().GetTeam(T).shortName));
	}
	Clubs.Append({TEXT("무소속"), TEXT("은퇴")});
	TSharedRef<SHorizontalBox> Picking = SNew(SHorizontalBox);
	if (DuelPick >= 0)
	{
		const PlayerId Other = Duel[1 - DuelPick];
		Picking->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 8)[Text((Other.IsValid() ? PlayerName(Other) + TEXT(" 선수와 ") : FString()) + TEXT("비교할 선수를 아래에서 누르세요"), 14, KbuGold, true)];
		Picking->AddSlot().AutoWidth().Padding(0, 0, 0, 8)[Press(TEXT("비교 그만두기"), [this] { DuelPick = -1; Session->Touch(); }, false, 11)];
	}
	const TSharedRef<SWidget> Page = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Picking]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(130)[Text(TEXT("이름"), 12, KbuDim)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(260).HeightOverride(32)[SAssignNew(WantBox, SEditableTextBox)
				.Text(FText::FromString(Wanted))
				.HintText(FText::FromString(TEXT("이름의 일부만 넣어도 됩니다")))
				.Font(Font(12))
				.OnTextChanged_Lambda([this](const FText& T) // 화면을 새로 만들면 글 상자를 잃으므로 목록만 바꾼다
					{
						Wanted = T.ToString();
						Scrolls.Remove(TEXT("search"));
						if (WantList)
						{
							WantList->SetContent(SearchResult());
						}
					})]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[Press(TEXT("지우기"), [this] { Wanted.Reset(); Session->Touch(); }, false, 11)]]
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("구단"), Clubs, WantTeam, [this](int32 I) { WantTeam = I; Scrolls.Remove(TEXT("search")); Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Choice(TEXT("포지션"), {TEXT("전체"), TEXT("투수"), TEXT("포수"), TEXT("내야수"), TEXT("외야수")}, WantPos, [this](int32 I) { WantPos = I; Session->Touch(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(40, 0)[Choice(TEXT("차례"), {TEXT("실력"), TEXT("어린 순"), TEXT("이름")}, WantSort, [this](int32 I) { WantSort = I; Session->Touch(); })]]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SAssignNew(WantList, SBox)];
	WantList->SetContent(SearchResult());
	return Page;
}

TSharedRef<SWidget> SKbuUi::SearchResult()
{
	using namespace kbu::domain;
	using kbu::universe::PlayerStatus;
	const auto& W = World();
	const auto& St = W.State();
	const auto& Report = Session->Franchise()->Report();
	const auto Teams = W.Pack().TopTeams();
	const int32 Clubs = static_cast<int32>(Teams.size());
	const FString Key = Wanted.TrimStartAndEnd();
	std::vector<PlayerId> List;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const auto& P = St.people[I];
		const PlayerId Id(static_cast<uint32>(I));
		const auto& Pl = W.Pack().GetPlayer(Id);
		const int32 Spot = static_cast<int32>(PositionIndex(Pl.primaryPosition));
		const bool bClub = WantTeam == 0 ? P.status != PlayerStatus::Retired || !Key.IsEmpty() : WantTeam <= Clubs ? P.org == Teams[WantTeam - 1] && P.status != PlayerStatus::Retired
			: WantTeam == Clubs + 1 ? P.status == PlayerStatus::FreeAgent : P.status == PlayerStatus::Retired;
		const bool bSpot = WantPos == 0 || (WantPos == 1 ? Pl.CanPitch() : WantPos == 2 ? Spot == 1 : WantPos == 3 ? Spot >= 2 && Spot <= 5 : Spot >= 6 && Spot <= 8);
		if (bClub && bSpot && (Key.IsEmpty() || KbuToFString(Pl.nameKo).Contains(Key)))
		{
			List.push_back(Id);
		}
	}
	std::vector<std::pair<double, PlayerId>> Sorted;
	for (const PlayerId Id : List)
	{
		Sorted.emplace_back(WantSort == 1 ? W.Age(Id, St.year) * 100.0 - W.Overall(Id) : -W.Overall(Id), Id);
	}
	std::sort(Sorted.begin(), Sorted.end(), [&](const auto& A, const auto& B)
		{ return WantSort == 2 ? W.Pack().GetPlayer(A.second).nameKo < W.Pack().GetPlayer(B.second).nameKo : A.first != B.first ? A.first < B.first : A.second.value < B.second.value; });
	constexpr int32 Most = 200;
	TArray<FRow> Rows;
	for (const auto& [Order_, Id] : Sorted)
	{
		if (Rows.Num() >= Most)
		{
			break;
		}
		const auto& P = St.people[Id.value];
		const auto& Pl = W.Pack().GetPlayer(Id);
		FString State = P.registered ? TEXT("1군") : P.status == PlayerStatus::Active ? (P.developmental ? TEXT("육성") : TEXT("퓨처스")) : *KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status)));
		State += P.injury.Active(St.date) ? TEXT(", 부상") : TEXT("");
		State += Pl.origin != Origin::Domestic ? TEXT(", 외국인") : TEXT("");
		FString Deal = TEXT("-");
		const auto& Paper = P.econ.contract;
		if (Paper.type != kbu::universe::ContractType::None && P.org.IsValid())
		{
			Deal = FString::Printf(TEXT("%s (~%d)"), *KbuToFString(kbu::universe::MoneyKo(Paper.SalaryFor(FMath::Clamp(St.year, Paper.startYear, Paper.endYear)))), Paper.endYear);
		}
		FString Stat = TEXT("-");
		if (const auto* R = Report.Find(Id); R && Pl.CanPitch() && R->pit.bf > 0)
		{
			Stat = FString::Printf(TEXT("%d경기 %s이닝 %d승 %d패 %d세 %.2f"), R->pit.g, *KbuToFString(R->pit.IpText()), R->pit.w, R->pit.l, R->pit.sv, R->pit.Era());
		}
		else if (R && R->bat.pa > 0)
		{
			Stat = FString::Printf(TEXT("%d경기 %.3f %d홈런 %d타점 OPS %.3f"), R->bat.g, R->bat.Avg(), R->bat.hr, R->bat.rbi, R->bat.Ops());
		}
		FRow Row;
		Row.Cells = {KbuToFString(Pl.nameKo), P.org.IsValid() ? KbuToFString(W.Pack().GetTeam(P.org).shortName) : FString(TEXT("-")), PosKo[PositionIndex(Pl.primaryPosition)], FString::FromInt(W.Age(Id, St.year)),
			FString::FromInt(W.Overall(Id)), State, Deal, Stat};
		Row.Color = Ours(P.org) ? KbuGold : KbuInk;
		Row.Click = [this, Id]
		{
			if (DuelPick < 0 || Id == Duel[1 - DuelPick]) // 같은 선수끼리는 비교하지 않는다
			{
				OpenPlayer(Id);
				return;
			}
			Duel[DuelPick] = Id;
			DuelPick = -1;
			Tab = ETab::Compare;
			Session->Touch();
		};
		Rows.Add(MoveTemp(Row));
	}
	const int32 Found = static_cast<int32>(Sorted.size());
	return Card(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Found == 0 ? FString(TEXT("맞는 선수가 없습니다")) : FString::Printf(TEXT("%d명%s  선수를 누르면 자세히 봅니다"), Found, Found > Most ? *FString::Printf(TEXT(" 가운데 앞 %d명"), Most) : TEXT("")), 12, KbuDim)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("이름"), 130}, {TEXT("구단"), 90}, {TEXT("포지션"), 60}, {TEXT("나이"), 50}, {TEXT("OVR"), 50}, {TEXT("상태"), 150}, {TEXT("연봉 (계약 끝)"), 190}, {TEXT("올해 1군 기록"), 340}}, Rows, -1.0f, TEXT("search"))]);
}

// ---------------------------------------------------------------- 부상·군 복무

TSharedRef<SWidget> SKbuUi::Absent()
{
	using namespace kbu::domain;
	using kbu::data::MilitaryStatus;
	using kbu::universe::PlayerStatus;
	const auto& W = World();
	const auto& St = W.State();
	const kbu::calendar::Date Today = St.date;
	auto ClubName = [&W](TeamId T) { return T.IsValid() ? KbuToFString(W.Pack().GetTeam(T).shortName) : FString(TEXT("-")); };
	auto Hurt = [&W](int32 Def) { return Def >= 0 && Def < static_cast<int32>(W.Pack().injuries.size()) ? KbuToFString(W.Pack().injuries[Def].nameKo) : FString(TEXT("부상")); };
	auto Day = [](const kbu::calendar::Date& D) { return KbuToFString(D.ToString()); };
	struct FLine
	{
		int32 Sort = 0;
		FRow Row;
	};
	TArray<FLine> Left;
	TArray<FLine> Right;
	int32 Injured = 0;
	int32 Serving = 0;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const auto& P = St.people[I];
		const PlayerId Id(static_cast<uint32>(I));
		if (!P.org.IsValid() || P.status == PlayerStatus::Retired || (bAllAbsent ? W.Pack().GetTeam(P.org).level != TeamLevel::First : P.org != Session->Franchise()->Team()))
		{
			continue;
		}
		const auto& Pl = W.Pack().GetPlayer(Id);
		TArray<FString> Who = {KbuToFString(Pl.nameKo), ClubName(P.org), PosKo[PositionIndex(Pl.primaryPosition)], FString::FromInt(W.Overall(Id))};
		auto Add = [&](TArray<FLine>& To, int32 Sort, TArray<FString> More)
		{
			FLine L;
			L.Sort = Sort;
			L.Row.Cells = Who;
			L.Row.Cells.Append(MoveTemp(More));
			L.Row.Click = [this, Id] { OpenPlayer(Id); };
			L.Row.bMark = bAllAbsent && Ours(P.org);
			To.Add(MoveTemp(L));
		};
		if (P.injury.Active(Today))
		{
			++Injured;
			if (AbsentLeft == 0)
			{
				const int32 More = P.injury.until - Today;
				// 부상자 명단에 있으면 그 기간도 채워야 올라올 수 있다
				const FString List = !P.il.active ? FString(TEXT("-")) : P.il.earliestReturn > P.injury.until ? FString::Printf(TEXT("%d일 (%s부터)"), P.il.days, *Day(P.il.earliestReturn)) : FString::Printf(TEXT("%d일"), P.il.days);
				Add(Left, More, {Hurt(P.injury.def), Day(P.injury.until), FString::Printf(TEXT("%d일"), More), List});
			}
		}
		const bool bServing = P.status == PlayerStatus::Military;
		Serving += bServing ? 1 : 0;
		if (AbsentRight == 0 && bServing)
		{
			Add(Right, P.discharge - Today, {P.military == MilitaryStatus::ServingSangmu ? TEXT("상무") : TEXT("일반"), Day(P.enlist), Day(P.discharge), FString::Printf(TEXT("%d일"), P.discharge - Today)});
		}
		else if (AbsentRight == 1 && !bServing && P.military == MilitaryStatus::Pending && Pl.origin == Origin::Domestic)
		{
			const int32 Age = W.Age(Id, St.year);
			Add(Right, -Age * 100 - W.Overall(Id), {FString::Printf(TEXT("%d세"), Age), P.sangmuAccepted ? TEXT("상무 합격") : P.sangmuApplied ? TEXT("상무 지원") : TEXT("-"), TEXT(""), TEXT("")});
		}
	}
	if (AbsentLeft == 1)
	{
		for (auto It = St.injuryLog.rbegin(); It != St.injuryLog.rend() && Left.Num() < 200; ++It)
		{
			if (!It->player.IsValid() || (!bAllAbsent && !Ours(It->team)))
			{
				continue;
			}
			const auto& Pl = W.Pack().GetPlayer(It->player);
			FLine L;
			L.Sort = Left.Num();
			L.Row.Cells = {KbuToFString(Pl.nameKo), ClubName(It->team), PosKo[PositionIndex(Pl.primaryPosition)], FString::FromInt(W.Overall(It->player)), Hurt(It->def), Day(It->start), FString::Printf(TEXT("%d일"), It->until - It->start), It->inGame ? TEXT("경기 중") : TEXT("훈련·일상")};
			L.Row.Click = [this, Id = It->player] { OpenPlayer(Id); };
			L.Row.bMark = bAllAbsent && Ours(It->team);
			Left.Add(MoveTemp(L));
		}
	}
	auto Rows = [](TArray<FLine>& Lines)
	{
		Lines.StableSort([](const FLine& A, const FLine& B) { return A.Sort < B.Sort; });
		TArray<FRow> Out;
		for (FLine& L : Lines)
		{
			Out.Add(MoveTemp(L.Row));
		}
		return Out;
	};
	auto Columns = [](std::initializer_list<FColumn> More)
	{
		TArray<FColumn> Out = {{TEXT("이름"), 104}, {TEXT("구단"), 64}, {TEXT("포지션"), 56}, {TEXT("OVR"), 44}};
		Out.Append(More);
		return Out;
	};
	const TArray<FRow> LeftRows = Rows(Left);
	const TArray<FRow> RightRows = Rows(Right);
	auto Side_ = [this](TSharedRef<SWidget> Pick, TSharedRef<SWidget> List, bool bEmpty, const TCHAR* None)
	{
		return Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Pick]
			+ SVerticalBox::Slot().AutoHeight()[Text(bEmpty ? None : TEXT(""), 12, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[List]);
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("보기"), {TEXT("우리 구단"), TEXT("모든 구단")}, bAllAbsent ? 1 : 0, [this](int32 I) { bAllAbsent = I == 1; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.54f).Padding(0, 0, 10, 0)[Side_(
				Choice(FString::Printf(TEXT("부상 %d명"), Injured), {TEXT("지금 빠진 선수"), TEXT("지난 부상")}, AbsentLeft, [this](int32 I) { AbsentLeft = I; Session->Touch(); }),
				Table(AbsentLeft == 0 ? Columns({{TEXT("부상"), 190}, {TEXT("낫는 날"), 100}, {TEXT("남은 날"), 64}, {TEXT("부상자 명단"), 170}}) : Columns({{TEXT("부상"), 190}, {TEXT("다친 날"), 100}, {TEXT("기간"), 70}, {TEXT("언제"), 100}}), LeftRows, -1.0f, TEXT("hurt")),
				LeftRows.IsEmpty(), TEXT("다친 선수가 없습니다"))]
			+ SHorizontalBox::Slot().FillWidth(0.46f)[Side_(
				Choice(FString::Printf(TEXT("군 복무 %d명"), Serving), {TEXT("복무 중"), TEXT("아직 안 간 선수")}, AbsentRight, [this](int32 I) { AbsentRight = I; Session->Touch(); }),
				Table(AbsentRight == 0 ? Columns({{TEXT("종류"), 56}, {TEXT("입대"), 100}, {TEXT("전역"), 100}, {TEXT("남은 날"), 76}}) : Columns({{TEXT("나이"), 60}, {TEXT("상무"), 110}}), RightRows, -1.0f, TEXT("army")),
				RightRows.IsEmpty(), AbsentRight == 0 ? TEXT("복무 중인 선수가 없습니다") : TEXT("해당하는 선수가 없습니다"))]];
}
TSharedRef<SWidget> SKbuUi::PlayerPage()
{
	using namespace kbu::domain;
	if (!Selected.IsValid())
	{
		return Card(Text(TEXT("로스터나 기록에서 선수를 누르면 여기에 나옵니다"), 13, KbuDim));
	}
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& Pl = W.Pack().GetPlayer(Selected);
	const auto& P = W.GetPerson(Selected);
	const auto& St = W.State();
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Add = [&Box](const FString& S, int32 Size = 13, const FLinearColor& C = KbuInk, float Top = 4.0f) { Box->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[Text(S, Size, C, Size > 20)]; };
	Box->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Logo(P.org) ? 12 : 0, 0)[Badge(P.org, 44)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s   %sOVR %d"), *KbuToFString(Pl.nameKo), P.org.IsValid() && P.uniform > 0 ? *FString::Printf(TEXT("%d번   "), P.uniform) : TEXT(""), W.Overall(Selected)), 24, KbuInk, true)]];
	Add(FString::Printf(TEXT("%s%d세, %s%s, %s투 %s타, %s, %.0fcm %.0fkg"), P.org.IsValid() ? *(TeamName(P.org) + TEXT(", ")) : TEXT(""), W.Age(Selected, St.year), *KbuToFString(std::string(kbu::universe::PlayerStatusKo(P.status))), P.registered ? TEXT(" (1군)") : TEXT(""),
			Pl.throws == Hand::Left ? TEXT("좌") : TEXT("우"), Pl.bats == BatSide::Left ? TEXT("좌") : Pl.bats == BatSide::Switch ? TEXT("양") : TEXT("우"), PosKo[PositionIndex(Pl.primaryPosition)],
			static_cast<double>(Pl.heightCm), static_cast<double>(Pl.weightKg)), 13, KbuDim);
	Add(FString::Printf(TEXT("컨디션 %+d   사기 %d   피로 %d   1군 등록일수 %d"), P.condition, P.morale, P.fatigue, P.serviceDays));
	if (P.injury.Active(St.date))
	{
		Add(TEXT("부상: ") + KbuToFString(P.injury.until.ToString()) + TEXT(" 까지"), 13, KbuBad);
	}
	if (Pl.CanPitch())
	{
		Add(FString::Printf(TEXT("구위 %d   제구 %d   커맨드 %d   변화 %d   체력 %d   직구 %.0fkm/h"), Pl.Pit(PitAttr::Stf), Pl.Pit(PitAttr::Ctl), Pl.Pit(PitAttr::Cmd), Pl.Pit(PitAttr::Brk), Pl.Pit(PitAttr::Sta), Pl.fastballKmh), 14, KbuInk, 16);
		FString Types = TEXT("구종: ");
		for (const auto& A : Pl.arsenal)
		{
			Types += KbuToFString(W.Pack().pitchTypes[A.typeIndex].nameKo) + TEXT("  ");
		}
		Add(Types);
	}
	if (Pl.role != RegisteredRole::Pitcher)
	{
		Add(FString::Printf(TEXT("컨택 좌 %d 우 %d   파워 좌 %d 우 %d   선구 %d   주력 %d"), Pl.Bat(BatAttr::ConL), Pl.Bat(BatAttr::ConR), Pl.Bat(BatAttr::PowL), Pl.Bat(BatAttr::PowR), Pl.Bat(BatAttr::Eye), Pl.Bat(BatAttr::Spd)), 14, KbuInk, 16);
		FString Field = TEXT("수비: ");
		for (std::size_t I = 1; I + 1 < kPositionCount; ++I)
		{
			Field += Pl.positionSkill[I] > 0 ? FString::Printf(TEXT("%s %d   "), PosKo[I], Pl.positionSkill[I]) : FString();
		}
		Add(Field);
	}
	Box->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 14, 0, 0)[Press(TEXT("다른 선수와 비교"), [this]
		{
			Duel = {Selected, PlayerId()};
			DuelPick = 1;
			Tab = ETab::Search;
			Session->Touch();
		}, false, 11)];
	if (P.org == F->Team() && !W.AiHandles(F->Team(), 0) && (P.registered || P.status == kbu::universe::PlayerStatus::Active))
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 18)[Press(P.registered ? TEXT("1군 말소") : TEXT("1군 등록"), [this, F, Key = Pl.sourceId, bOff = P.registered] { Say(F->Command(bOff ? "deregister" : "register", {Key})); }, true)];
	}
	const auto& Deal = P.econ.contract;
	if (Deal.type != kbu::universe::ContractType::None)
	{
		Add(FString::Printf(TEXT("계약: %s  %d~%d년  연봉 %s"), *KbuToFString(std::string(kbu::universe::ContractTypeKo(Deal.type))), Deal.startYear, Deal.endYear,
				*KbuToFString(kbu::universe::MoneyKo(Deal.SalaryFor(FMath::Clamp(St.year, Deal.startYear, Deal.endYear))))), 13, KbuDim, 16);
	}
	if (P.org == F->Team() && P.status == kbu::universe::PlayerStatus::Active && Pl.origin == Origin::Domestic)
	{
		TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		if (!bAskRelease)
		{
			Out->AddSlot().AutoWidth()[Press(TEXT("방출"), [this] { bAskRelease = true; Session->Touch(); }, false, 11)];
		}
		else
		{
			Out->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("정말 방출할까요? 되돌릴 수 없고, 다른 구단이 데려갈 수 있습니다"), 12, KbuBad)];
			Out->AddSlot().AutoWidth()[Press(TEXT("방출한다"), [this, F, Key = Pl.sourceId] { bAskRelease = false; Say(F->Command("release", {Key})); }, true, 11)];
			Out->AddSlot().AutoWidth().Padding(6, 0)[Press(TEXT("취소"), [this] { bAskRelease = false; Session->Touch(); }, false, 11)];
		}
		Box->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 12)[Out];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.42f).Padding(0, 0, 10, 0)[Card(Box)]
		+ SHorizontalBox::Slot().FillWidth(0.58f)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Choice(TEXT("기록"), {TEXT("연도별"), TEXT("상황별"), TEXT("수비")}, PageKind, [this](int32 I) { PageKind = I; Session->Touch(); })]
			+ SVerticalBox::Slot().FillHeight(1.0f)[PageKind == 1 ? Splits() : PageKind == 2 ? Fielding() : Career()]];
}

TSharedRef<SWidget> SKbuUi::Transactions()
{
	const auto& W = World();
	const TeamId Team = Session->Franchise()->Team();
	const auto& List = W.State().txns;
	TArray<FRow> Rows;
	for (auto It = List.rbegin(); It != List.rend() && Rows.Num() < 300; ++It)
	{
		if (It->type == kbu::universe::TxnType::UserCommand || (TxnFilter == 0 && It->team != Team && It->team2 != Team))
		{ // 사용자 명령은 재현용 내부 기록이다
			continue;
		}
		FRow R;
		R.Cells = {KbuToFString(It->date.ToString()), KbuToFString(std::string(kbu::universe::TxnTypeKo(It->type))), It->player.IsValid() ? KbuToFString(W.Pack().GetPlayer(It->player).nameKo) : FString(),
			TeamName(It->team) + (It->team2.IsValid() ? TEXT(" → ") + TeamName(It->team2) : FString()), KbuToFString(It->note)};
		if (It->player.IsValid())
		{
			R.Click = [this, Id = It->player] { OpenPlayer(Id); };
		}
		Rows.Add(MoveTemp(R));
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("거래"), {TEXT("우리 구단"), TEXT("전체")}, TxnFilter, [this](int32 I) { TxnFilter = I; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Table({{TEXT("날짜"), 110}, {TEXT("구분"), 130}, {TEXT("선수"), 110}, {TEXT("구단"), 240}, {TEXT("내용"), 420}}, Rows))];
}

// ---------------------------------------------------------------- 영입·계약

namespace
{
using kbu::universe::Money;
using kbu::universe::PlayerStatus;

FString MoneyText(Money M)
{
	return KbuToFString(kbu::universe::MoneyKo(M));
}

FString PosText(const kbu::domain::Player& Pl)
{
	return Pl.CanPitch() ? (Pl.Pit(kbu::domain::PitAttr::Sta) >= 55 ? TEXT("선발") : TEXT("불펜")) : PosKo[kbu::domain::PositionIndex(Pl.primaryPosition)];
}

Money RoundTo(double V)
{
	return static_cast<Money>(FMath::RoundToDouble(V / 100.0)) * 100; // 100만 원 단위
}

bool Toggle(std::vector<PlayerId>& List, PlayerId Id, std::size_t Max)
{
	const auto It = std::find(List.begin(), List.end(), Id);
	if (It != List.end())
	{
		List.erase(It);
		return true;
	}
	if (List.size() < Max)
	{
		List.push_back(Id);
		return true;
	}
	return false;
}
} // namespace

TSharedRef<SWidget> SKbuUi::Market()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const int32 Area = MarketKind == 3 ? 2 : 1;
	const int32 Season = W.State().date.Month() >= 10 ? W.State().date.Year() + 1 : W.State().date.Year();
	const auto* Purse = W.Finance(F->Team());
	if (FParse::Param(FCommandLine::Get(), TEXT("KbuPick")) && Give.empty() && !Target.IsValid())
	{ // 화면 확인용: 고른 상태로 시작
		for (std::size_t I = 0; I < W.State().people.size(); ++I)
		{
			const auto& P = W.State().people[I];
			const PlayerId Id(static_cast<uint32>(I));
			const bool bMine = P.org == F->Team() && P.status == PlayerStatus::Active && W.Pack().GetPlayer(Id).origin == kbu::domain::Origin::Domestic;
			if (bMine && W.Overall(Id) > 70 && Give.size() < 2)
			{
				Give.push_back(Id);
			}
			if (P.org == W.Pack().TopTeams()[0] && P.status == PlayerStatus::Active && W.Overall(Id) > 75 && Get.empty())
			{
				Get.push_back(Id);
			}
			if (!Target.IsValid() && (MarketKind == 1 ? P.econ.faFiled && P.status == PlayerStatus::FreeAgent : bMine && P.econ.demand > 0))
			{
				Target = Id;
			}
		}
	}
	TSharedRef<SVerticalBox> Top = SNew(SVerticalBox);
	Top->AddSlot().AutoHeight()[Choice(TEXT("업무"), {TEXT("트레이드"), TEXT("FA·무소속"), TEXT("연봉"), TEXT("신인 드래프트")}, MarketKind, [this](int32 I) { MarketKind = I; Target = PlayerId(); Session->Touch(); })];
	Top->AddSlot().AutoHeight().Padding(0, 6)[Text(FString::Printf(TEXT("소속선수 %d / %d명     %d년 연봉 %s / 예산 %s"), kbu::universe::ContractedCount(W.State(), F->Team(), true), W.TopRules().roster.contractedMax,
		Season, *MoneyText(W.Payroll(F->Team(), Season)), Purse ? *MoneyText(Purse->budget) : TEXT("-")), 12, KbuDim)];
	if (W.AiHandles(F->Team(), Area))
	{
		Top->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[Text(Area == 2 ? TEXT("드래프트는 AI 가 맡고 있습니다") : TEXT("계약과 트레이드는 AI 가 맡고 있습니다"), 12, KbuGold)]
			+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("내가 맡기"), [this, F, Area] { Say(F->Command("delegate", {Area == 2 ? "draft" : "contract", "user"})); }, true, 11)]];
		return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Top];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Top]
		+ SVerticalBox::Slot().FillHeight(1.0f)[MarketKind == 1 ? FreeAgents() : MarketKind == 2 ? Salaries() : MarketKind == 3 ? DraftRoom() : TradeDesk()];
}

TSharedRef<SWidget> SKbuUi::TradeDesk()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	std::vector<TeamId> Others = W.Pack().TopTeams();
	Others.erase(std::remove(Others.begin(), Others.end(), F->Team()), Others.end());
	Partner = FMath::Clamp(Partner, 0, static_cast<int32>(Others.size()) - 1);
	const TeamId Other = Others[Partner];
	const int32 Season = St.date.Month() >= 11 ? St.date.Year() + 1 : St.date.Year();
	// 그사이 팀을 옮긴 선수는 뺀다
	auto Clean = [&St](std::vector<PlayerId>& List, TeamId Org) { List.erase(std::remove_if(List.begin(), List.end(), [&](PlayerId Id) { return St.people[Id.value].org != Org; }), List.end()); };
	Clean(Give, F->Team());
	Clean(Get, Other);
	auto Pile = [&](TeamId Org, std::vector<PlayerId>& Chosen, const FString& Key)
	{
		std::vector<PlayerId> List;
		for (const PlayerId Id : W.OrgPlayers(Org))
		{
			if (St.people[Id.value].status == PlayerStatus::Active && W.Pack().GetPlayer(Id).origin == kbu::domain::Origin::Domestic)
			{
				List.push_back(Id);
			}
		}
		std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return W.Overall(A) > W.Overall(B); });
		TArray<FRow> Rows;
		for (const PlayerId Id : List)
		{
			const auto& Pl = W.Pack().GetPlayer(Id);
			const auto& P = St.people[Id.value];
			FRow Row;
			Row.Cells = {KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(W.Age(Id, Season)), FString::FromInt(W.Overall(Id)), P.registered ? TEXT("1군") : P.developmental ? TEXT("육성") : TEXT("퓨처스"), MoneyText(P.econ.contract.SalaryFor(Season))};
			Row.bMark = std::find(Chosen.begin(), Chosen.end(), Id) != Chosen.end();
			Row.Click = [this, &Chosen, Id] { Toggle(Chosen, Id, 3); Session->Touch(); };
			Row.Button = TEXT("정보");
			Row.Run = [this, Id] { OpenPlayer(Id); };
			Rows.Add(MoveTemp(Row));
		}
		return Table({{TEXT("이름"), 90}, {TEXT("자리"), 50}, {TEXT("나이"), 45}, {TEXT("OVR"), 45}, {TEXT("소속"), 60}, {TEXT("연봉"), 110}}, Rows, -1.0f, Key);
	};
	auto Names = [&W](const std::vector<PlayerId>& List)
	{
		TArray<FString> Out;
		for (const PlayerId Id : List)
		{
			Out.Add(KbuToFString(W.Pack().GetPlayer(Id).nameKo));
		}
		return Out.IsEmpty() ? FString(TEXT("(선수를 누르세요)")) : FString::Join(Out, TEXT(", "));
	};
	FString Verdict = TEXT("한쪽에 세 명까지 고를 수 있습니다");
	FLinearColor Color = KbuDim;
	const bool bReady = !Give.empty() && !Get.empty();
	if (bReady)
	{
		if (const auto O = W.JudgeTrade(F->Team(), Other, Give, Get); O)
		{
			Verdict = FString::Printf(TEXT("%s 평가: 받는 가치 %.1f, 내주는 가치 %.1f  →  %s"), *TeamName(Other), O.Value().gets, O.Value().gives, O.Value().Accepts() ? TEXT("받아들일 듯합니다") : TEXT("거절할 듯합니다"));
			Color = O.Value().Accepts() ? KbuGood : KbuBad;
		}
		else
		{
			Verdict = KbuToFString(O.GetError().message);
		}
	}
	TArray<FString> TeamNames;
	for (const TeamId T : Others)
	{
		TeamNames.Add(KbuToFString(W.Pack().GetTeam(T).shortName));
	}
	TSharedRef<SHorizontalBox> Deal = SNew(SHorizontalBox);
	Deal->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(Names(Give) + TEXT("   ↔   ") + Names(Get), 14, KbuInk, true)];
	if (bReady)
	{
		Deal->AddSlot().AutoWidth().Padding(16, 0, 0, 0)[Press(TEXT("제안하기"), [this, F, Other]
			{
				auto Join = [this](const std::vector<PlayerId>& List)
				{
					std::string Out;
					for (const PlayerId Id : List)
					{
						Out += (Out.empty() ? "" : ",") + World().Pack().GetPlayer(Id).sourceId;
					}
					return Out;
				};
				Say(F->Command("trade", {World().Pack().GetTeam(Other).sourceId, Join(Give), Join(Get)}));
			}, true, 12)];
		Deal->AddSlot().AutoWidth().Padding(6, 0)[Press(TEXT("비우기"), [this] { Give.clear(); Get.clear(); Session->Touch(); }, false, 12)];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("상대 구단"), TeamNames, Partner, [this](int32 I) { Partner = I; Get.clear(); Scrolls.Remove(TEXT("get")); Session->Touch(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 2)[Deal]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(Verdict, 12, Color)]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 10, 0)[Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("내줄 선수"), 12, KbuGold)]
				+ SVerticalBox::Slot().FillHeight(1.0f)[Pile(F->Team(), Give, TEXT("give"))])]
			+ SHorizontalBox::Slot().FillWidth(0.5f)[Card(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("받을 선수"), 12, KbuGold)]
				+ SVerticalBox::Slot().FillHeight(1.0f)[Pile(Other, Get, TEXT("get"))])]];
}

TSharedRef<SWidget> SKbuUi::FreeAgents()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto* U = W.User(F->Team());
	const int32 Season = St.date.Month() >= 7 ? St.date.Year() + 1 : St.date.Year();
	std::vector<PlayerId> Filed;
	std::vector<PlayerId> Free;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const PlayerId Id(static_cast<uint32>(I));
		if (St.people[I].status == PlayerStatus::FreeAgent && W.Pack().GetPlayer(Id).origin == kbu::domain::Origin::Domestic)
		{
			(St.people[I].econ.faFiled ? Filed : Free).push_back(Id);
		}
	}
	auto Better = [&W](PlayerId A, PlayerId B) { return W.Overall(A) > W.Overall(B); };
	std::sort(Filed.begin(), Filed.end(), Better);
	std::sort(Free.begin(), Free.end(), Better);
	if (Free.size() > 150)
	{
		Free.resize(150);
	}
	TArray<FRow> Rows;
	for (const PlayerId Id : Filed)
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		const auto& E = St.people[Id.value].econ;
		FString Mine = TEXT("-");
		for (const auto& O : U->faOffers)
		{
			Mine = O.player == Id ? FString::Printf(TEXT("%d년 연 %s"), O.years, *MoneyText(O.annual)) : Mine;
		}
		FRow Row;
		Row.Cells = {KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(W.Age(Id, Season)), FString::FromInt(W.Overall(Id)), KbuToFString(std::string(kbu::universe::FaGradeKo(E.faGrade))),
			E.faFrom.IsValid() ? KbuToFString(W.Pack().GetTeam(E.faFrom).shortName) : TEXT("-"), MoneyText(W.FaAnnualValue(Id, Season)), Mine};
		Row.bMark = Id == Target;
		Row.Click = [this, Id] { OpenPlayer(Id); };
		Row.Button = TEXT("제시");
		Row.Run = [this, Id] { Target = Id; OfferStep = 2; OfferYears = 2; Session->Touch(); };
		Rows.Add(MoveTemp(Row));
	}
	TArray<FRow> Others;
	for (const PlayerId Id : Free)
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		FRow Row;
		Row.Cells = {KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(W.Age(Id, Season)), FString::FromInt(W.Overall(Id))};
		Row.Click = [this, Id] { OpenPlayer(Id); };
		Row.Button = TEXT("계약");
		Row.Run = [this, F, Key = Pl.sourceId] { Say(F->Command("sign", {Key})); };
		Others.Add(MoveTemp(Row));
	}
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("FA 시장 %d명"), Rows.Num()), 12, KbuGold)];
	if (Rows.IsEmpty())
	{
		Left->AddSlot().AutoHeight()[Text(FString::Printf(TEXT("지금은 열려 있지 않습니다. %d월 %d일에 공시됩니다"), W.TopRules().economy.faOpenMmdd / 100, W.TopRules().economy.faOpenMmdd % 100), 12, KbuDim)];
	}
	else
	{
		if (Target.IsValid() && std::find(Filed.begin(), Filed.end(), Target) != Filed.end())
		{
			const int32 MaxYears = static_cast<int32>(W.Economy().faMaxYears);
			TArray<FString> Years;
			for (int32 Y = 1; Y <= MaxYears; ++Y)
			{
				Years.Add(FString::Printf(TEXT("%d년"), Y));
			}
			OfferYears = FMath::Clamp(OfferYears, 1, MaxYears);
			const double Rates[] = {0.8, 0.9, 1.0, 1.1, 1.25, 1.5};
			const Money Worth = W.FaAnnualValue(Target, Season);
			TArray<FString> Prices;
			for (const double R : Rates)
			{
				Prices.Add(MoneyText(RoundTo(Worth * R)));
			}
			OfferStep = FMath::Clamp(OfferStep, 0, 5);
			const Money Annual = RoundTo(Worth * Rates[OfferStep]);
			Left->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Choice(PlayerName(Target), Years, OfferYears - 1, [this](int32 I) { OfferYears = I + 1; Session->Touch(); })]
				+ SVerticalBox::Slot().AutoHeight()[Choice(TEXT("연 금액"), Prices, OfferStep, [this](int32 I) { OfferStep = I; Session->Touch(); })]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(130, 4, 0, 0)[Press(FString::Printf(TEXT("%d년 총액 %s 제시"), OfferYears, *MoneyText(Annual * OfferYears)), [this, F, Annual]
					{
						const std::string Key = World().Pack().GetPlayer(Target).sourceId;
						const int32 Years = OfferYears;
						Target = PlayerId();
						Say(F->Command("faoffer", {Key, std::to_string(Years), std::to_string(Annual)}));
					}, true, 12)]];
		}
		Left->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("선수는 며칠 뒤 여러 구단 제시 중에서 고릅니다. 연봉 예산을 넘는 제시는 무효입니다"), 11, KbuDim)];
		Left->AddSlot().FillHeight(1.0f)[Table({{TEXT("이름"), 80}, {TEXT("자리"), 48}, {TEXT("나이"), 42}, {TEXT("OVR"), 42}, {TEXT("등급"), 42}, {TEXT("원소속"), 60}, {TEXT("시장 가치(연)"), 120}, {TEXT("우리 제시"), 140}}, Rows, -1.0f, TEXT("fa"))];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.64f).Padding(0, 0, 10, 0)[Card(Left)]
		+ SHorizontalBox::Slot().FillWidth(0.36f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("무소속 선수  (최저 연봉 %s)"), *MoneyText(W.MinSalary(St.date.Month() >= 10 ? St.date.Year() + 1 : St.date.Year()))), 12, KbuGold)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("이름"), 90}, {TEXT("자리"), 50}, {TEXT("나이"), 50}, {TEXT("OVR"), 50}}, Others, -1.0f, TEXT("free"))])];
}

TSharedRef<SWidget> SKbuUi::Salaries()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto* U = W.User(F->Team());
	std::vector<PlayerId> List;
	bool bTalks = false;
	for (const PlayerId Id : W.OrgPlayers(F->Team()))
	{
		bTalks |= St.people[Id.value].econ.demand > 0;
	}
	const int32 Next = bTalks && St.date.Month() == 1 ? St.date.Year() : St.date.Year() + 1;
	for (const PlayerId Id : W.OrgPlayers(F->Team()))
	{
		const auto& P = St.people[Id.value];
		if (P.status != PlayerStatus::Active || P.developmental || W.Pack().GetPlayer(Id).origin != kbu::domain::Origin::Domestic)
		{
			continue;
		}
		if (bTalks ? P.econ.demand > 0 : !P.econ.contract.Active(Next))
		{
			List.push_back(Id);
		}
	}
	std::sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return W.Overall(A) > W.Overall(B); });
	TArray<FRow> Rows;
	for (const PlayerId Id : List)
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		const auto& E = St.people[Id.value].econ;
		FString Ours = E.offer > 0 ? MoneyText(E.offer) : FString(TEXT("-"));
		for (const auto& [Who, M] : U->offers)
		{
			Ours = Who == Id ? MoneyText(M) : Ours;
		}
		FRow Row;
		Row.Cells = {KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(W.Age(Id, Next)), FString::FromInt(W.Overall(Id)), MoneyText(E.contract.SalaryFor(E.contract.endYear)), MoneyText(W.FairSalary(Id, Next)),
			E.demand > 0 ? MoneyText(E.demand) : FString(TEXT("-")), Ours, E.arbitration ? TEXT("조정 신청") : W.FaEligible(Id) ? TEXT("FA 자격") : TEXT("")};
		Row.bMark = Id == Target;
		Row.Click = [this, Id] { OpenPlayer(Id); };
		if (!E.arbitration)
		{
			Row.Button = TEXT("제시");
			Row.Run = [this, Id] { Target = Id; OfferStep = 2; Session->Touch(); };
		}
		Rows.Add(MoveTemp(Row));
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(bTalks ? TEXT("협상 중입니다. 요구액에 가까울수록 빨리 끝나고, 마감일까지 못 정하면 구단 제시액으로 계약합니다")
		: TEXT("협상은 12월 1일에 시작합니다. 미리 정한 금액이 첫 제시액이 됩니다. 정하지 않은 선수는 프런트가 정합니다"), 12, KbuDim)];
	if (Target.IsValid() && std::find(List.begin(), List.end(), Target) != List.end())
	{
		const auto& E = St.people[Target.value].econ;
		TArray<Money> Values;
		for (int32 K = 0; K < 5; ++K)
		{
			const double V = bTalks ? FMath::Lerp(static_cast<double>(E.offer), static_cast<double>(E.demand), K / 4.0) : static_cast<double>(W.FairSalary(Target, Next)) * (0.8 + 0.1 * K);
			Values.Add(bTalks && K == 4 ? E.demand : FMath::Max(RoundTo(V), W.MinSalary(Next)));
		}
		TArray<FString> Names;
		for (const Money V : Values)
		{
			Names.Add(MoneyText(V));
		}
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Choice(PlayerName(Target), Names, -1, [this, F, Values](int32 I)
			{
				const std::string Key = World().Pack().GetPlayer(Target).sourceId;
				Target = PlayerId();
				Say(F->Command("offer", {Key, std::to_string(Values[I])}));
			})];
	}
	Box->AddSlot().FillHeight(1.0f)[Table({{TEXT("이름"), 100}, {TEXT("자리"), 55}, {TEXT("나이"), 50}, {TEXT("OVR"), 50}, {TEXT("지금 연봉"), 130}, {TEXT("적정 연봉"), 130}, {TEXT("선수 요구"), 130}, {TEXT("구단 제시"), 130}, {TEXT("비고"), 90}}, Rows, -1.0f, TEXT("salary"))];
	return Card(Box);
}

TSharedRef<SWidget> SKbuUi::DraftRoom()
{
	const auto F = Session->Franchise();
	const auto& W = World();
	const auto& St = W.State();
	const auto* U = W.User(F->Team());
	const kbu::calendar::Date Day = W.NextDraftDay();
	std::vector<PlayerId> Pool = W.DraftPool();
	auto Send = [this, F](const std::vector<PlayerId>& Wish)
	{
		std::vector<std::string> Keys;
		for (const PlayerId Id : Wish)
		{
			Keys.push_back(World().Pack().GetPlayer(Id).sourceId);
		}
		Say(F->Command("draftlist", Keys));
	};
	if (Pool.empty())
	{
		TArray<FRow> Rows;
		std::vector<PlayerId> Ours;
		int32 Last = 0;
		for (const PlayerId Id : W.OrgPlayers(F->Team()))
		{
			Last = St.people[Id.value].draftTeam == F->Team() && St.people[Id.value].draftPick > 0 ? FMath::Max(Last, St.people[Id.value].draftYear) : Last;
		}
		for (const PlayerId Id : W.OrgPlayers(F->Team()))
		{
			if (Last > 0 && St.people[Id.value].draftYear == Last && St.people[Id.value].draftTeam == F->Team())
			{
				Ours.push_back(Id);
			}
		}
		std::sort(Ours.begin(), Ours.end(), [&St](PlayerId A, PlayerId B) { return St.people[A.value].draftPick < St.people[B.value].draftPick; });
		for (const PlayerId Id : Ours)
		{
			const auto& Pl = W.Pack().GetPlayer(Id);
			FRow Row;
			Row.Cells = {FString::Printf(TEXT("%d라운드 전체 %d번"), St.people[Id.value].draftRound, St.people[Id.value].draftPick), KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(W.Age(Id, St.date.Year())), FString::FromInt(W.Overall(Id))};
			Row.Click = [this, Id] { OpenPlayer(Id); };
			Rows.Add(MoveTemp(Row));
		}
		return Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Text(FString::Printf(TEXT("다음 드래프트는 %s 입니다. %s"), *KbuToFString(Day.ToString()), Day - St.date <= 30 ? TEXT("하루를 진행하면 지원자가 공개됩니다") : TEXT("지원자는 30일 전에 공개됩니다")), 13, KbuDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Rows.IsEmpty() ? FString() : FString::Printf(TEXT("%d년 우리 지명"), Last), 12, KbuGold)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("순번"), 150}, {TEXT("이름"), 110}, {TEXT("자리"), 60}, {TEXT("나이"), 50}, {TEXT("OVR"), 50}}, Rows)]);
	}
	// 스카우트 순위: 지금 실력과 장래성을 함께 본 우리 구단의 평가 (오차가 있다)
	std::map<uint32, double> Grade;
	for (const PlayerId Id : Pool)
	{
		Grade[Id.value] = W.DraftScout(F->Team(), Id, Day);
	}
	std::sort(Pool.begin(), Pool.end(), [&Grade](PlayerId A, PlayerId B) { return Grade[A.value] != Grade[B.value] ? Grade[A.value] > Grade[B.value] : A < B; });
	std::map<uint32, int32> Scout;
	for (std::size_t K = 0; K < Pool.size(); ++K)
	{
		Scout[Pool[K].value] = static_cast<int32>(K) + 1;
	}
	const std::vector<PlayerId> Wish = U->draftList;
	TArray<FRow> Rows;
	for (const PlayerId Id : Pool)
	{
		const auto& Pl = W.Pack().GetPlayer(Id);
		using kbu::domain::EntryPath;
		FRow Row;
		Row.Cells = {KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(W.Age(Id, Day.Year())), Pl.entryPath == EntryPath::HighSchool ? TEXT("고졸") : Pl.entryPath == EntryPath::College ? TEXT("대졸") : Pl.entryPath == EntryPath::Overseas ? TEXT("해외") : TEXT("독립"),
			FString::Printf(TEXT("%.0fcm %.0fkg"), static_cast<double>(Pl.heightCm), static_cast<double>(Pl.weightKg)), FString::FromInt(W.Overall(Id)), FString::FromInt(Scout[Id.value])};
		const bool bIn = std::find(Wish.begin(), Wish.end(), Id) != Wish.end();
		Row.bMark = bIn;
		Row.Click = [this, Id] { OpenPlayer(Id); };
		Row.Button = bIn ? TEXT("빼기") : TEXT("고르기");
		Row.Run = [Send, Wish, Id]
		{
			std::vector<PlayerId> Next = Wish;
			Toggle(Next, Id, 200);
			Send(Next);
		};
		Rows.Add(MoveTemp(Row));
	}
	TArray<FRow> Mine;
	for (std::size_t K = 0; K < Wish.size(); ++K)
	{
		const auto& Pl = W.Pack().GetPlayer(Wish[K]);
		FRow Row;
		Row.Cells = {FString::FromInt(static_cast<int32>(K) + 1), KbuToFString(Pl.nameKo), PosText(Pl), FString::FromInt(Scout.count(Wish[K].value) ? Scout[Wish[K].value] : 0)};
		Row.Click = [this, Id = Wish[K]] { OpenPlayer(Id); };
		if (K > 0)
		{
			Row.Button = TEXT("위로");
			Row.Run = [Send, Wish, K]
			{
				std::vector<PlayerId> Next = Wish;
				std::swap(Next[K], Next[K - 1]);
				Send(Next);
			};
		}
		Mine.Add(MoveTemp(Row));
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.64f).Padding(0, 0, 10, 0)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("지원자 %d명  (지명일 %s)"), Rows.Num(), *KbuToFString(Day.ToString())), 12, KbuGold)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("이름"), 90}, {TEXT("자리"), 50}, {TEXT("나이"), 45}, {TEXT("출신"), 50}, {TEXT("체격"), 110}, {TEXT("지금 OVR"), 75}, {TEXT("스카우트 순위"), 110}}, Rows, -1.0f, TEXT("pool"))])]
		+ SHorizontalBox::Slot().FillWidth(0.36f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("희망 순서"), 12, KbuGold)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("우리 차례에 남아 있는 첫 선수를 지명합니다.\n목록이 끝나면 스카우트 순위대로 지명합니다"), 11, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("순서"), 45}, {TEXT("이름"), 90}, {TEXT("자리"), 50}, {TEXT("순위"), 50}}, Mine, -1.0f, TEXT("wish"))])];
}

// ---------------------------------------------------------------- 조작 안내

TSharedRef<SWidget> SKbuUi::Help()
{
	UKbuSession* S = Session;
	auto Keys = [this](const TCHAR* Title, const TArray<TArray<FString>>& Lines)
	{
		TArray<FRow> Rows;
		for (const TArray<FString>& L : Lines)
		{
			FRow R;
			R.Cells = L;
			Rows.Add(MoveTemp(R));
		}
		return Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Title, 15, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("할 일"), 190}, {TEXT("키보드·마우스"), 210}, {TEXT("게임패드"), 150}}, Rows)]);
	};
	TArray<TArray<FString>> Pitch;
	const bool bClassic = S->PitchKind == 3;
	Pitch.Add({TEXT("던질 곳 정하기"), TEXT("마우스 움직이기"), TEXT("왼쪽 스틱")});
	Pitch.Add({bClassic ? TEXT("구종 고르고 던지기") : TEXT("구종 고르기"), TEXT("W A S D Z X C"), TEXT("Y X B RB LB RT LT")});
	if (S->PitchKind == 0)
	{
		Pitch.Add({TEXT("미터 시작"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("초록 칸에서 멈추기"), TEXT("스페이스"), TEXT("A")});
	}
	else if (S->PitchKind == 1)
	{
		Pitch.Add({TEXT("미터 시작"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("초록 칸에서 멈추기 (힘)"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("파란 칸에서 멈추기 (정확도)"), TEXT("스페이스"), TEXT("A")});
	}
	else if (S->PitchKind == 2)
	{
		Pitch.Add({TEXT("조준 원 시작"), TEXT("스페이스"), TEXT("A")});
		Pitch.Add({TEXT("원이 가장 작을 때 멈추기"), TEXT("스페이스"), TEXT("A")});
	}
	Pitch.Add({TEXT("전력 투구 켜고 끄기"), TEXT("F"), TEXT("왼쪽 스틱 누르기")});
	Pitch.Add({TEXT("AI 추천대로 던지기"), TEXT("R"), TEXT("오른쪽 스틱 누르기")});

	TArray<TArray<FString>> Bat;
	if (S->BatKind == 1)
	{
		Bat.Add({TEXT("공을 따라가기"), TEXT("마우스 움직이기"), TEXT("왼쪽 스틱")});
		Bat.Add({TEXT("파워 스윙"), TEXT("A"), TEXT("X")});
		Bat.Add({TEXT("일반 스윙"), TEXT("S"), TEXT("B")});
		Bat.Add({TEXT("컨택 스윙"), TEXT("D"), TEXT("RB")});
	}
	else
	{
		Bat.Add({TEXT("스윙 (공이 홈에 올 때)"), TEXT("스페이스"), TEXT("A")});
		Bat.Add({TEXT("일반·컨택·파워 바꾸기"), TEXT("1  2  3"), TEXT("-")});
		if (S->BatKind == 2)
		{
			Bat.Add({TEXT("노리는 칸 (왼쪽·가운데·오른쪽)"), TEXT("← ↑ →"), TEXT("십자 버튼")});
		}
	}
	Bat.Add({TEXT("공 지켜보기"), TEXT("아무것도 누르지 않기"), TEXT("같음")});
	Bat.Add({TEXT("번트 (마우스 위치로 방향)"), TEXT("F"), TEXT("왼쪽 스틱 누르기")});
	Bat.Add({TEXT("AI 에게 이 공 맡기기"), TEXT("R"), TEXT("오른쪽 스틱 누르기")});

	const TArray<TArray<FString>> Rest = {{TEXT("작전 창 열고 닫기"), TEXT("Tab"), TEXT("보기 버튼")}, {TEXT("목록에서 고르기"), TEXT("↑ ↓ 와 Enter, 또는 마우스"), TEXT("십자 버튼과 A")},
		{TEXT("멈추기"), TEXT("P"), TEXT("메뉴 버튼")}, {TEXT("화면 시점 바꾸기"), TEXT("V"), TEXT("-")}, {TEXT("다음 타석까지 넘기기 (관전)"), TEXT("스페이스"), TEXT("A")}, {TEXT("다시보기 닫기"), TEXT("아무 조작 키"), TEXT("아무 버튼")}};
	return Full(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Text(TEXT("조작 안내와 설정"), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Press(S->Match() ? TEXT("경기로 돌아가기") : TEXT("닫기"), [this] { ShowHelp(false); }, true, 14)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 12)[Text(TEXT("아래에서 방식을 바꾸면 안내도 그 방식에 맞게 바뀝니다. 처음에는 '미터 2단계', '타이밍만', '1.5배 느리게'가 쉽습니다."), 12, KbuDim)]
		+ SVerticalBox::Slot().AutoHeight()[Card(Settings())]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 12, 0, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 8, 0)[Keys(TEXT("투구"), Pitch)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 8, 0)[Keys(TEXT("타격"), Bat)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Keys(TEXT("경기 중"), Rest)]]);
}

// ---------------------------------------------------------------- 저장 목록

TSharedRef<SWidget> SKbuUi::Saves()
{
	UKbuSession* S = Session;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FString& File : S->SaveFiles())
	{
		const FKbuSaveInfo Info = FKbuFranchise::Peek(S->SavePath(File));
		const FString Label = Info.bGood ? FString::Printf(TEXT("%s   %s   (%s)"), Info.Team.IsEmpty() ? *FPaths::GetBaseFilename(File) : *Info.Team, *Info.Date, *FPaths::GetBaseFilename(File)) : File + TEXT("  (읽을 수 없음)");
		const bool bOpen = Managing == File;
		Box->AddSlot().AutoHeight().Padding(0, 2)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(54).VAlign(VAlign_Center)[Badge(TeamByName(Info.Team), 32)]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(420)[Press(Label, [S, File] { S->OpenFranchise(File); })]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[Press(TEXT("관리"), [this, File, bOpen] { Managing = bOpen ? FString() : File; bAskDelete = false; Session->Touch(); }, bOpen)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)[Text(Info.bGood ? Info.Saved + TEXT(" 저장") : FString(), 11, KbuDim)]];
		if (!bOpen)
		{
			continue;
		}
		TSharedRef<SVerticalBox> Inside = SNew(SVerticalBox);
		Inside->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Text(TEXT("전 저장으로 되돌리면 지금 저장과 자리를 바꿉니다. 다시 누르면 원래대로 돌아옵니다"), 11, KbuDim)];
		bool bAny = false;
		for (int32 I = 1; I <= FKbuFranchise::Backups; ++I)
		{
			const FKbuSaveInfo Old = FKbuFranchise::Peek(S->SavePath(File), I);
			if (!Old.bGood)
			{
				continue;
			}
			bAny = true;
			Inside->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2)[Press(FString::Printf(TEXT("%s 로 되돌리기  (%s 저장)"), *Old.Date, *Old.Saved), [this, S, File, I]
				{
					FKbuFranchise::SwapBackup(S->SavePath(File), I, S->Message);
					S->Touch();
				}, false, 11)];
		}
		if (!bAny)
		{
			Inside->AddSlot().AutoHeight()[Text(TEXT("전 저장이 없습니다"), 11, KbuDim)];
		}
		TSharedRef<SHorizontalBox> Drop = SNew(SHorizontalBox);
		if (!bAskDelete)
		{
			Drop->AddSlot().AutoWidth()[Press(TEXT("이 구단 지우기"), [this] { bAskDelete = true; Session->Touch(); }, false, 11)];
		}
		else
		{
			Drop->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Text(TEXT("전 저장까지 모두 지웁니다. 되돌릴 수 없습니다"), 12, KbuBad)];
			Drop->AddSlot().AutoWidth()[Press(TEXT("지운다"), [this, S, File]
				{
					bAskDelete = false;
					Managing.Reset();
					FKbuFranchise::Remove(S->SavePath(File), S->Message);
					S->Touch();
				}, true, 11)];
			Drop->AddSlot().AutoWidth().Padding(6, 0)[Press(TEXT("취소"), [this] { bAskDelete = false; Session->Touch(); }, false, 11)];
		}
		Inside->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Drop];
		Box->AddSlot().AutoHeight().Padding(0, 2, 0, 8)[Card(Inside)];
	}
	return Box;
}

// ---------------------------------------------------------------- 선수의 연도별 기록

TSharedRef<SWidget> SKbuUi::Career()
{
	using namespace kbu::domain;
	const auto& W = World();
	const auto& Pl = W.Pack().GetPlayer(Selected);
	const auto& P = W.GetPerson(Selected);
	const bool bPitcher = Pl.role == RegisteredRole::Pitcher;
	const std::vector<FKbuYearLine> Lines = Session->Franchise()->Career(Selected);
	std::map<int32, int32> Ovr;
	for (const auto& O : P.ovrHistory)
	{
		Ovr[O.year] = O.ovr;
	}
	if (P.status != kbu::universe::PlayerStatus::Retired && !Ovr.count(W.State().year))
	{
		Ovr[W.State().year] = W.Overall(Selected);
	}
	std::set<int32> Years;
	for (const auto& [Y, O] : Ovr)
	{
		Years.insert(Y);
	}
	for (const auto& L : Lines)
	{
		Years.insert(L.Year);
	}
	auto N = [](int32 V) { return FString::FromInt(V); };
	auto D = [](double V, int32 Digits) { V = FMath::Abs(V) < 0.5 * FMath::Pow(10.0, -Digits) ? 0.0 : V; return FString::Printf(TEXT("%.*f"), Digits, V); };
	auto Stats = [&](const kbu::stats::BattingStats& B, const kbu::stats::PitchingStats& Q, double Rate, double War) -> TArray<FString>
	{
		return bPitcher ? TArray<FString>{N(Q.g), N(Q.gs), KbuToFString(Q.IpText()), N(Q.w), N(Q.l), N(Q.sv), N(Q.hld), Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), N(Q.so), N(Q.bb + Q.ibb), Rate >= 0.0 ? D(Rate, 2) : TEXT(""), D(War, 1)}
						: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.hr), N(B.rbi), N(B.sb), D(B.Obp(), 3), D(B.Slg(), 3), D(B.Ops(), 3), Rate >= 0.0 ? D(Rate, 0) : TEXT(""), D(War, 1)};
	};
	TArray<FRow> Rows;
	kbu::stats::BattingStats Bat[2];
	kbu::stats::PitchingStats Pit[2];
	double War[2] = {};
	int32 Seasons[2] = {};
	// 운영을 시작하기 전의 실제 연도별 기록
	const auto& Real = Session->Franchise()->RealYears();
	for (const auto& L : Real.Of(Selected, bPitcher))
	{
		const auto& B = L.line.bat;
		const auto& Q = L.line.pit;
		FRow R;
		R.Cells = {N(L.year), TEXT(""), TEXT("실제"), KbuToFString(Real.teams[L.team])};
		R.Cells.Append(bPitcher ? TArray<FString>{N(Q.g), TEXT("-"), KbuToFString(Q.IpText()), N(Q.w), N(Q.l), N(Q.sv), N(Q.hld), Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), N(Q.so), N(Q.bb)}
								: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.hr), N(B.rbi), N(B.sb), L.runs ? D(B.Obp(), 3) : TEXT("-"), D(B.Slg(), 3), L.runs ? D(B.Ops(), 3) : TEXT("-")});
		R.Color = FLinearColor(0.30f, 0.55f, 0.95f);
		Rows.Add(MoveTemp(R));
	}
	for (const int32 Y : Years)
	{
		bool bFirst = true;
		for (const auto& L : Lines)
		{
			if (L.Year != Y)
			{
				continue;
			}
			const double Mine = bPitcher ? L.PitWar : L.BatWar;
			FRow R;
			R.Cells = {bFirst ? N(Y) : FString(), bFirst && Ovr.count(Y) ? N(Ovr[Y]) : FString(), L.League == 0 ? TEXT("1군") : TEXT("퓨처스"), L.Team.IsValid() ? KbuToFString(W.Pack().GetTeam(L.Team).shortName) : TEXT("-")};
			R.Cells.Append(Stats(L.Bat, L.Pit, bPitcher ? L.Fip : L.Wrc, Mine));
			if (L.League != 0)
			{
				R.Color = FLinearColor(0.62f, 0.66f, 0.72f);
			}
			Rows.Add(MoveTemp(R));
			Bat[L.League].Add(L.Bat);
			Pit[L.League].Add(L.Pit);
			War[L.League] += Mine;
			++Seasons[L.League];
			bFirst = false;
		}
		if (bFirst)
		{
			FRow R;
			R.Cells = {N(Y), Ovr.count(Y) ? N(Ovr[Y]) : FString(), TEXT("기록 없음")};
			R.Color = KbuDim;
			Rows.Add(MoveTemp(R));
		}
	}
	for (int32 I = 0; I < 2; ++I)
	{
		if (Seasons[I] > 0)
		{
			FRow R;
			R.Cells = {TEXT("통산"), TEXT(""), I == 0 ? TEXT("1군") : TEXT("퓨처스"), FString::Printf(TEXT("%d시즌"), Seasons[I])};
			R.Cells.Append(Stats(Bat[I], Pit[I], -1.0, War[I]));
			R.Color = KbuGold;
			Rows.Add(MoveTemp(R));
		}
	}
	// 운영을 시작하기 전의 실제 기록까지 더한 통산. 실제 자료에 없는 항목은 비운다
	const kbu::universe::CareerLine Whole = Session->Franchise()->Desk().Career(Selected);
	const bool bReal = bPitcher ? Whole.pit.g > Pit[0].g : Whole.bat.g > Bat[0].g;
	if (bReal)
	{
		const auto& B = Whole.bat;
		const auto& Q = Whole.pit;
		FRow R;
		R.Cells = {TEXT("KBO"), TEXT(""), TEXT("통산"), TEXT("전체")};
		R.Cells.Append(bPitcher ? TArray<FString>{N(Q.g), TEXT("-"), KbuToFString(Q.IpText()), N(Q.w), N(Q.l), N(Q.sv), N(Q.hld), Q.outs > 0 ? D(Q.Era(), 2) : TEXT("-"), N(Q.so), N(Q.bb + Q.ibb)}
								: TArray<FString>{N(B.g), N(B.pa), D(B.Avg(), 3), N(B.h), N(B.hr), N(B.rbi), N(B.sb), TEXT("-"), D(B.Slg(), 3), TEXT("-")});
		R.Color = KbuGood;
		Rows.Add(MoveTemp(R));
	}
	TArray<FColumn> Columns = {{TEXT("연도"), 58}, {TEXT("OVR"), 50}, {TEXT("리그"), 74}, {TEXT("구단"), 64}};
	const TArray<FString> Names = bPitcher ? TArray<FString>{TEXT("경기"), TEXT("선발"), TEXT("이닝"), TEXT("승"), TEXT("패"), TEXT("세"), TEXT("홀"), TEXT("평균자책"), TEXT("탈삼진"), TEXT("볼넷"), TEXT("FIP"), TEXT("WAR")}
										   : TArray<FString>{TEXT("경기"), TEXT("타석"), TEXT("타율"), TEXT("안타"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("출루"), TEXT("장타"), TEXT("OPS"), TEXT("wRC+"), TEXT("WAR")};
	for (const FString& Name : Names)
	{
		Columns.Add({Name, Name.Len() >= 4 ? 72.0f : Name == TEXT("이닝") || Name == TEXT("탈삼진") ? 66.0f : 56.0f});
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[Text(TEXT("연도별 기록"), 13, KbuGold, true)];
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(bReal ? TEXT("파란 줄은 구단 운영을 시작하기 전의 실제 KBO 1군 기록입니다. KBO 통산은 그 기록까지 모두 더한 값입니다") : TEXT("이 구단 운영을 시작한 해부터 나옵니다. 지난해 OVR 은 시즌이 끝났을 때의 값입니다"), 11, KbuDim)];
	TArray<FString> Prizes;
	for (const auto& A : W.State().awards)
	{
		if (A.player == Selected && A.league == 0)
		{
			Prizes.Add(FString::Printf(TEXT("%d %s%s"), A.year, *KbuToFString(std::string(kbu::universe::AwardTypeKo(A.type))), A.type == kbu::universe::AwardType::Title ? *(TEXT(" ") + KbuToFString(std::string(kbu::universe::TitleKo(A.key)))) : TEXT("")));
		}
	}
	if (!Prizes.IsEmpty())
	{
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(STextBlock).Text(FText::FromString(TEXT("수상: ") + FString::Join(Prizes, TEXT(", ")))).Font(Font(12)).ColorAndOpacity(KbuInk).AutoWrapText(true)];
	}
	Box->AddSlot().FillHeight(1.0f)[Table(Columns, Rows, -1.0f, TEXT("career"))];
	return Card(Box);
}

TSharedRef<SWidget> SKbuUi::Splits()
{
	using kbu::stats::Split;
	using kbu::stats::SplitLine;
	const TSharedRef<SWidget> Bar = YearBar();
	const bool bPitcher = World().Pack().GetPlayer(Selected).role == kbu::domain::RegisteredRole::Pitcher;
	const auto* R = Session->Franchise()->Report(StatYear, StatLeague).Find(Selected);
	TArray<FRow> Rows;
	if (R)
	{
		const auto& Parts = bPitcher ? R->pitSplits : R->batSplits;
		auto Add = [&Rows](const FString& Name, const SplitLine& L, const FLinearColor& Color = KbuInk)
		{
			if (L.pa == 0)
			{
				return;
			}
			auto N = [](int32 V) { return FString::FromInt(V); };
			auto D = [](double V, bool bAny) { return bAny ? FString::Printf(TEXT("%.3f"), V) : FString(TEXT("-")); };
			FRow Row;
			Row.Cells = {Name, N(L.pa), D(L.Avg(), L.ab > 0), D(L.Obp(), true), D(L.Slg(), L.ab > 0), D(L.Obp() + L.Slg(), L.ab > 0), N(L.h), N(L.d2 + L.d3), N(L.hr), N(L.rbi), N(L.bb), N(L.so)};
			Row.Color = Color;
			Rows.Add(MoveTemp(Row));
		};
		auto Head = [&Rows](const TCHAR* Name)
		{
			FRow Row;
			Row.Cells = {Name};
			Row.Color = KbuDim;
			Rows.Add(MoveTemp(Row));
		};
		auto At = [&Parts](Split S) -> const SplitLine& { return Parts[static_cast<std::size_t>(S)]; };
		SplitLine All = At(Split::Home);
		All.Add(At(Split::Away));
		Add(TEXT("전체"), All, KbuGold);
		Head(TEXT("구장"));
		Add(TEXT("홈 경기"), At(Split::Home));
		Add(TEXT("원정 경기"), At(Split::Away));
		Head(TEXT("상대"));
		Add(bPitcher ? TEXT("왼손 타자") : TEXT("왼손 투수"), At(Split::VsLeft));
		Add(bPitcher ? TEXT("오른손 타자") : TEXT("오른손 투수"), At(Split::VsRight));
		Head(TEXT("주자"));
		Add(TEXT("득점권"), At(Split::RunnersInScoringPosition));
		Add(TEXT("주자 없음"), At(Split::BasesEmpty));
		const TTuple<const TCHAR*, Split, Split> Groups[] = {{TEXT("이닝"), Split::Inning1To3, Split::MonthFirst}, {TEXT("월"), Split::MonthFirst, Split::CountFirst}, {TEXT("볼카운트"), Split::CountFirst, Split::Count}};
		for (const auto& [Name, From, Until] : Groups)
		{
			Head(Name);
			for (std::size_t I = static_cast<std::size_t>(From); I < static_cast<std::size_t>(Until); ++I)
			{
				Add(KbuToFString(kbu::stats::SplitName(I)), Parts[I]);
			}
		}
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(Rows.IsEmpty() ? TEXT("이 시즌에는 기록이 없습니다") : bPitcher ? TEXT("타자가 이 투수를 상대로 낸 성적입니다 (낮을수록 좋습니다)") : TEXT("정규시즌 기록입니다"), 12, KbuDim)];
	Box->AddSlot().FillHeight(1.0f)[Table({{TEXT("상황"), 130}, {TEXT("타석"), 56}, {bPitcher ? TEXT("피안타율") : TEXT("타율"), 76}, {TEXT("출루"), 64}, {TEXT("장타"), 64}, {TEXT("OPS"), 64}, {TEXT("안타"), 54}, {TEXT("2·3루타"), 72}, {TEXT("홈런"), 54}, {TEXT("타점"), 54}, {TEXT("볼넷"), 54}, {TEXT("삼진"), 54}}, Rows, -1.0f, TEXT("splits"))];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Bar]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Box)];
}

TSharedRef<SWidget> SKbuUi::Fielding()
{
	const TSharedRef<SWidget> Bar = YearBar();
	const auto& W = World();
	const auto* R = Session->Franchise()->Report(StatYear, StatLeague).Find(Selected);
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	auto Innings = [](int32 Outs) { return FString::Printf(TEXT("%d%s"), Outs / 3, Outs % 3 == 0 ? TEXT("") : Outs % 3 == 1 ? TEXT("⅓") : TEXT("⅔")); };
	if (!R || R->fld.TotalOuts() == 0)
	{
		Box->AddSlot().AutoHeight()[Text(TEXT("이 시즌에는 수비 기록이 없습니다"), 12, KbuDim)];
	}
	else
	{
		const auto& G = R->fld;
		const int32 Tries = G.po + G.a + G.e;
		TArray<FRow> Rows;
		for (std::size_t I = 0; I + 1 < kbu::domain::kPositionCount; ++I)
		{
			if (G.games[I] > 0)
			{
				FRow Row;
				Row.Cells = {PosKo[I], FString::FromInt(G.games[I]), Innings(G.outs[I]), FString::FromInt(G.chances[I]), FString::Printf(TEXT("%+.1f"), G.oaa[I]), W.Pack().GetPlayer(Selected).positionSkill[I] > 0 ? FString::FromInt(W.Pack().GetPlayer(Selected).positionSkill[I]) : FString(TEXT("-"))};
				Rows.Add(MoveTemp(Row));
			}
		}
		const TPair<const TCHAR*, FString> Sums[] = {{TEXT("수비율"), Tries > 0 ? FString::Printf(TEXT("%.3f"), static_cast<double>(G.po + G.a) / Tries) : FString(TEXT("-"))}, {TEXT("자살"), FString::FromInt(G.po)}, {TEXT("보살"), FString::FromInt(G.a)},
			{TEXT("실책"), FString::FromInt(G.e)}, {TEXT("더 잡은 아웃"), FString::Printf(TEXT("%+.1f"), G.TotalOaa())}, {TEXT("막은 점수"), FString::Printf(TEXT("%+.1f"), R->fieldingRuns)}};
		TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
		for (const auto& [Name, Value] : Sums)
		{
			Line->AddSlot().AutoWidth().Padding(0, 0, 34, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Name, 11, KbuDim)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Text(Value, 18, KbuInk, true)]];
		}
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Line];
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("'더 잡은 아웃'은 같은 타구에서 평균 수비수보다 아웃을 몇 개 더 잡았는지입니다"), 11, KbuDim)];
		Box->AddSlot().FillHeight(1.0f)[Table({{TEXT("위치"), 70}, {TEXT("경기"), 70}, {TEXT("수비 이닝"), 100}, {TEXT("맡은 타구"), 100}, {TEXT("더 잡은 아웃"), 110}, {TEXT("위치 숙련도"), 110}}, Rows)];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Bar]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Card(Box)];
}

// ---------------------------------------------------------------- 선수 비교

TSharedRef<SWidget> SKbuUi::Compare()
{
	using namespace kbu::domain;
	const auto& W = World();
	const auto& St = W.State();
	if (!Duel[0].IsValid() || !Duel[1].IsValid())
	{
		return Card(Text(TEXT("선수 화면에서 '다른 선수와 비교'를 누르면 두 선수를 나란히 봅니다"), 13, KbuDim));
	}
	// 이름, 두 값, 어느 쪽이 나은지 (+1 높을수록, -1 낮을수록, 0 견주지 않음)
	struct FLine
	{
		FString Name;
		FString Value[2];
		double Number[2] = {};
		int32 Better = 0;
		bool bHas[2] = {false, false};
	};
	auto Block = [](const TCHAR* Title, const TArray<FLine>& Lines)
	{
		TSharedRef<SScrollBox> Box = SNew(SScrollBox);
		Box->AddSlot().Padding(0, 0, 0, 8)[Text(Title, 13, KbuGold, true)];
		for (const FLine& L : Lines)
		{
			const bool bBoth = L.bHas[0] && L.bHas[1] && L.Better != 0;
			auto Cell = [&L, bBoth](int32 I)
			{
				const bool bWin = bBoth && (L.Number[I] - L.Number[1 - I]) * L.Better > 1e-9;
				return Text(L.Value[I].IsEmpty() ? FString(TEXT("-")) : L.Value[I], 13, bWin ? KbuGood : KbuInk, bWin);
			};
			Box->AddSlot().Padding(0, 3)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.34f).HAlign(HAlign_Right).VAlign(VAlign_Center)[Cell(0)]
				+ SHorizontalBox::Slot().FillWidth(0.32f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(L.Name, 11, KbuDim)]
				+ SHorizontalBox::Slot().FillWidth(0.34f).HAlign(HAlign_Left).VAlign(VAlign_Center)[Cell(1)]];
		}
		return Card(Box);
	};
	const Player* Pl[2] = {&W.Pack().GetPlayer(Duel[0]), &W.Pack().GetPlayer(Duel[1])};
	const kbu::universe::Person* P[2] = {&W.GetPerson(Duel[0]), &W.GetPerson(Duel[1])};
	auto Num = [](double V, int32 Digits) { return FString::Printf(TEXT("%.*f"), Digits, V); };

	TArray<FLine> Skill;
	TArray<FLine> Year;
	TArray<FLine> Total;
	TArray<FLine> Paper;
	const bool bArm = Pl[0]->CanPitch() || Pl[1]->CanPitch();
	const bool bBat = Pl[0]->role != RegisteredRole::Pitcher || Pl[1]->role != RegisteredRole::Pitcher;
	auto Both = [](TArray<FLine>& To, const TCHAR* Name, int32 Better, TFunctionRef<bool(int32, double&, FString&)> Read)
	{
		FLine L;
		L.Name = Name;
		L.Better = Better;
		for (int32 I = 0; I < 2; ++I)
		{
			L.bHas[I] = Read(I, L.Number[I], L.Value[I]);
		}
		To.Add(MoveTemp(L));
	};
	auto Whole = [&Both](TArray<FLine>& To, const TCHAR* Name, TFunctionRef<bool(int32)> Has, TFunctionRef<int32(int32)> Value, int32 Better = 1)
	{
		Both(To, Name, Better, [&](int32 I, double& V, FString& S) { if (!Has(I)) { return false; } V = Value(I); S = FString::FromInt(Value(I)); return true; });
	};
	auto Always = [](int32) { return true; };
	Whole(Skill, TEXT("OVR"), Always, [&](int32 I) { return W.Overall(Duel[I]); });
	Whole(Skill, TEXT("나이"), Always, [&](int32 I) { return W.Age(Duel[I], St.year); }, 0);
	if (bBat)
	{
		auto Has = [&](int32 I) { return Pl[I]->role != RegisteredRole::Pitcher; };
		const TPair<const TCHAR*, BatAttr> Keys[] = {{TEXT("컨택 (왼손 투수)"), BatAttr::ConL}, {TEXT("컨택 (오른손 투수)"), BatAttr::ConR}, {TEXT("파워 (왼손 투수)"), BatAttr::PowL}, {TEXT("파워 (오른손 투수)"), BatAttr::PowR}, {TEXT("선구안"), BatAttr::Eye}, {TEXT("주력"), BatAttr::Spd},
			{TEXT("도루"), BatAttr::Stl}, {TEXT("수비 범위"), BatAttr::FldRange}, {TEXT("포구"), BatAttr::FldHands}, {TEXT("어깨"), BatAttr::ArmStr}, {TEXT("송구 정확도"), BatAttr::ArmAcc}};
		for (const auto& [Name, Key] : Keys)
		{
			Whole(Skill, Name, Has, [&, K = Key](int32 I) { return Pl[I]->Bat(K); });
		}
	}
	if (bArm)
	{
		auto Has = [&](int32 I) { return Pl[I]->CanPitch(); };
		const TPair<const TCHAR*, PitAttr> Keys[] = {{TEXT("구위"), PitAttr::Stf}, {TEXT("제구"), PitAttr::Ctl}, {TEXT("커맨드"), PitAttr::Cmd}, {TEXT("변화구"), PitAttr::Brk}, {TEXT("체력"), PitAttr::Sta}, {TEXT("위기관리"), PitAttr::Clu}, {TEXT("견제"), PitAttr::Hld}};
		for (const auto& [Name, Key] : Keys)
		{
			Whole(Skill, Name, Has, [&, K = Key](int32 I) { return Pl[I]->Pit(K); });
		}
		Both(Skill, TEXT("직구 km/h"), 1, [&](int32 I, double& V, FString& S) { V = Pl[I]->fastballKmh; S = Num(V, 0); return Pl[I]->CanPitch() ? true : (S.Reset(), false); });
	}

	const TSharedRef<SWidget> Bar = YearBar();
	const auto& Report = Session->Franchise()->Report(StatYear, StatLeague);
	const kbu::stats::PlayerReport* R[2] = {Report.Find(Duel[0]), Report.Find(Duel[1])};
	kbu::stats::BattingStats Bat[2];
	kbu::stats::PitchingStats Pit[2];
	double War[2] = {};
	int32 Seasons[2] = {};
	for (int32 I = 0; I < 2; ++I)
	{
		for (const FKbuYearLine& L : Session->Franchise()->Career(Duel[I]))
		{
			if (L.League == 0)
			{
				Bat[I].Add(L.Bat);
				Pit[I].Add(L.Pit);
				War[I] += L.BatWar + L.PitWar;
				++Seasons[I];
			}
		}
	}
	auto Stats = [&](TArray<FLine>& To, TFunctionRef<const kbu::stats::BattingStats*(int32)> B, TFunctionRef<const kbu::stats::PitchingStats*(int32)> Q)
	{
		using FB = kbu::stats::BattingStats;
		using FP = kbu::stats::PitchingStats;
		auto ByBat = [&](const TCHAR* Name, int32 Digits, int32 Better, TFunctionRef<double(const FB&)> Get_)
		{
			Both(To, Name, Better, [&](int32 I, double& V, FString& S) { const FB* L = B(I); if (!L || L->pa == 0) { return false; } V = Get_(*L); S = Num(V, Digits); return true; });
		};
		auto ByArm = [&](const TCHAR* Name, int32 Digits, int32 Better, TFunctionRef<double(const FP&)> Get_)
		{
			Both(To, Name, Better, [&](int32 I, double& V, FString& S) { const FP* L = Q(I); if (!L || L->bf == 0) { return false; } V = Get_(*L); S = Num(V, Digits); return true; });
		};
		if (bBat)
		{
			ByBat(TEXT("타자 경기"), 0, 1, [](const FB& L) { return L.g; });
			ByBat(TEXT("타석"), 0, 1, [](const FB& L) { return L.pa; });
			ByBat(TEXT("타율"), 3, 1, [](const FB& L) { return L.Avg(); });
			ByBat(TEXT("출루율"), 3, 1, [](const FB& L) { return L.Obp(); });
			ByBat(TEXT("장타율"), 3, 1, [](const FB& L) { return L.Slg(); });
			ByBat(TEXT("OPS"), 3, 1, [](const FB& L) { return L.Ops(); });
			ByBat(TEXT("안타"), 0, 1, [](const FB& L) { return L.h; });
			ByBat(TEXT("홈런"), 0, 1, [](const FB& L) { return L.hr; });
			ByBat(TEXT("타점"), 0, 1, [](const FB& L) { return L.rbi; });
			ByBat(TEXT("도루"), 0, 1, [](const FB& L) { return L.sb; });
		}
		if (bArm)
		{
			ByArm(TEXT("투수 경기"), 0, 1, [](const FP& L) { return L.g; });
			ByArm(TEXT("이닝"), 1, 1, [](const FP& L) { return L.outs / 3 + (L.outs % 3) * 0.1; });
			ByArm(TEXT("승"), 0, 1, [](const FP& L) { return L.w; });
			ByArm(TEXT("패"), 0, 0, [](const FP& L) { return L.l; });
			ByArm(TEXT("세이브"), 0, 1, [](const FP& L) { return L.sv; });
			ByArm(TEXT("홀드"), 0, 1, [](const FP& L) { return L.hld; });
			ByArm(TEXT("평균자책"), 2, -1, [](const FP& L) { return L.Era(); });
			ByArm(TEXT("이닝당 출루"), 2, -1, [](const FP& L) { return L.Whip(); });
			ByArm(TEXT("탈삼진"), 0, 1, [](const FP& L) { return L.so; });
			ByArm(TEXT("볼넷"), 0, 0, [](const FP& L) { return L.bb + L.ibb; });
		}
	};
	Stats(Year, [&](int32 I) { return R[I] ? &R[I]->bat : nullptr; }, [&](int32 I) { return R[I] ? &R[I]->pit : nullptr; });
	Both(Year, TEXT("WAR"), 1, [&](int32 I, double& V, FString& S) { if (!R[I]) { return false; } V = R[I]->war; S = Num(V, 1); return true; });
	Whole(Total, TEXT("1군 시즌"), Always, [&](int32 I) { return Seasons[I]; }, 0);
	Stats(Total, [&](int32 I) { return &Bat[I]; }, [&](int32 I) { return &Pit[I]; });
	Both(Total, TEXT("WAR"), 1, [&](int32 I, double& V, FString& S) { V = War[I]; S = Num(V, 1); return Seasons[I] > 0; });

	// 실제 기록까지 더한 통산
	const kbu::universe::CareerLine Ever[2] = {Session->Franchise()->Desk().Career(Duel[0]), Session->Franchise()->Desk().Career(Duel[1])};
	for (int32 K = 0; K < static_cast<int32>(kbu::universe::kRecordStats); ++K)
	{
		const auto Stat = static_cast<kbu::universe::RecordStat>(K);
		if (Stat != kbu::universe::RecordStat::Outs && kbu::universe::RecordValue(Ever[0], Stat) + kbu::universe::RecordValue(Ever[1], Stat) > 0)
		{
			Whole(Total, *(TEXT("KBO 통산 ") + KbuToFString(std::string(kbu::universe::RecordStatKo(Stat)))), Always, [&](int32 I) { return kbu::universe::RecordValue(Ever[I], Stat); });
		}
	}

	auto Deal = [&](int32 I) -> const kbu::universe::Contract* { const auto& C = P[I]->econ.contract; return C.type != kbu::universe::ContractType::None && P[I]->org.IsValid() ? &C : nullptr; };
	Both(Paper, TEXT("구단"), 0, [&](int32 I, double&, FString& S) { S = P[I]->org.IsValid() ? KbuToFString(W.Pack().GetTeam(P[I]->org).shortName) : FString(TEXT("없음")); return true; });
	Both(Paper, TEXT("상태"), 0, [&](int32 I, double&, FString& S) { S = P[I]->registered ? FString(TEXT("1군")) : KbuToFString(std::string(kbu::universe::PlayerStatusKo(P[I]->status))); return true; });
	Both(Paper, TEXT("포지션"), 0, [&](int32 I, double&, FString& S) { S = PosText(*Pl[I]); return true; });
	Both(Paper, TEXT("투타"), 0, [&](int32 I, double&, FString& S) { S = FString::Printf(TEXT("%s투 %s타"), Pl[I]->throws == Hand::Left ? TEXT("좌") : TEXT("우"), Pl[I]->bats == BatSide::Left ? TEXT("좌") : Pl[I]->bats == BatSide::Switch ? TEXT("양") : TEXT("우")); return true; });
	Both(Paper, TEXT("체격"), 0, [&](int32 I, double&, FString& S) { S = FString::Printf(TEXT("%.0fcm %.0fkg"), static_cast<double>(Pl[I]->heightCm), static_cast<double>(Pl[I]->weightKg)); return true; });
	Both(Paper, TEXT("연봉"), 0, [&](int32 I, double&, FString& S) { const auto* C = Deal(I); S = C ? MoneyText(C->SalaryFor(FMath::Clamp(St.year, C->startYear, C->endYear))) : FString(); return C != nullptr; });
	Both(Paper, TEXT("계약"), 0, [&](int32 I, double&, FString& S) { const auto* C = Deal(I); S = C ? FString::Printf(TEXT("%s ~%d년"), *KbuToFString(std::string(kbu::universe::ContractTypeKo(C->type))), C->endYear) : FString(); return C != nullptr; });
	Whole(Paper, TEXT("1군 등록일수"), Always, [&](int32 I) { return P[I]->serviceDays; }, 0);

	auto Name = [&](int32 I)
	{
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(6).HeightOverride(30)[SNew(SImage).Image(White()).ColorAndOpacity(TeamColor(P[I]->org))]];
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Badge(P[I]->org, 34)];
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)[Text(KbuToFString(Pl[I]->nameKo), 22, KbuInk, true)];
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Press(TEXT("선수 보기"), [this, I] { OpenPlayer(Duel[I]); }, false, 11)];
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[Press(TEXT("다른 선수로"), [this, I] { DuelPick = I; Tab = ETab::Search; Session->Touch(); }, false, 11)];
		return Box;
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Name(0)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26, 0)[Text(TEXT("대"), 14, KbuDim)]
			+ SHorizontalBox::Slot().AutoWidth()[Name(1)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Bar]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.27f).Padding(0, 0, 8, 0)[Block(TEXT("능력치"), Skill)]
			+ SHorizontalBox::Slot().FillWidth(0.24f).Padding(0, 0, 8, 0)[Block(*FString::Printf(TEXT("%d년 %s"), StatYear, StatLeague == 0 ? TEXT("1군") : TEXT("퓨처스")), Year)]
			+ SHorizontalBox::Slot().FillWidth(0.24f).Padding(0, 0, 8, 0)[Block(TEXT("1군 통산 (구단 운영 시작 뒤)"), Total)]
			+ SHorizontalBox::Slot().FillWidth(0.25f)[Block(TEXT("계약·신상"), Paper)]];
}

// ---------------------------------------------------------------- 시상·역대

TSharedRef<SWidget> SKbuUi::Honors()
{
	TSharedPtr<SWidget> Page;
	switch (HonorKind)
	{
	case 1: Page = AllStars(); break;
	case 2: Page = Tournaments(); break;
	case 3: Page = HallOfFame(); break;
	default: Page = Seasons(); break;
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Choice(TEXT("보기"), {TEXT("시즌과 시상"), TEXT("올스타전"), TEXT("국제대회"), TEXT("명예의 전당·영구결번")}, HonorKind, [this](int32 I) { HonorKind = I; Session->Touch(); })]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Page.ToSharedRef()];
}

TSharedRef<SWidget> SKbuUi::AllStars()
{
	using kbu::universe::AwardType;
	const auto& W = World();
	const auto& St = W.State();
	if (St.allStars.empty())
	{
		return Card(Text(TEXT("아직 열린 올스타전이 없습니다. 해마다 7월에 열립니다"), 13, KbuDim));
	}
	auto Named = [&W](int32 I) { const auto& N = W.LeagueSettings().allStarNames[I]; return N.empty() ? FString::Printf(TEXT("올스타 %d"), I + 1) : KbuToFString(N); };
	auto Winner = [&](int32 Year, AwardType Type) -> const kbu::universe::AwardRecord*
	{
		for (const auto& A : St.awards)
		{
			if (A.year == Year && A.league == 0 && A.type == Type)
			{
				return &A;
			}
		}
		return nullptr;
	};
	auto Who = [&](const kbu::universe::AwardRecord* A) { return A && A->player.IsValid() ? KbuToFString(W.Pack().GetPlayer(A->player).nameKo) + (A->team.IsValid() ? TEXT(" (") + KbuToFString(W.Pack().GetTeam(A->team).shortName) + TEXT(")") : FString()) : FString(TEXT("-")); };
	const auto* Seen = &St.allStars.back();
	for (const auto& A : St.allStars)
	{
		Seen = A.year == HonorYear ? &A : Seen;
	}
	TArray<FRow> Years;
	for (auto It = St.allStars.rbegin(); It != St.allStars.rend(); ++It)
	{
		FRow R;
		R.Cells = {FString::FromInt(It->year), FString::Printf(TEXT("%d : %d"), It->runs[0], It->runs[1]), Who(Winner(It->year, AwardType::AllStarMvp)), Who(Winner(It->year, AwardType::HrDerby))};
		R.bMark = &*It == Seen;
		R.Click = [this, Y = It->year] { HonorYear = Y; Session->Touch(); };
		Years.Add(MoveTemp(R));
	}
	TSharedRef<SHorizontalBox> Sides = SNew(SHorizontalBox);
	for (int32 I = 0; I < 2; ++I)
	{
		std::vector<PlayerId> List = Seen->rosters[I];
		std::stable_sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return kbu::domain::PositionIndex(W.Pack().GetPlayer(A).primaryPosition) < kbu::domain::PositionIndex(W.Pack().GetPlayer(B).primaryPosition); });
		TArray<FRow> Rows;
		for (const PlayerId Id : List)
		{
			const auto& P = St.people[Id.value];
			TeamId Then = P.org; // 그해에 뛰던 구단 (지난 시즌은 기록에 남아 있다)
			for (const auto& S : P.history)
			{
				Then = S.year == Seen->year && S.level == 0 ? S.team : Then;
			}
			const auto* Mvp = Winner(Seen->year, AwardType::AllStarMvp);
			const auto* Derby = Winner(Seen->year, AwardType::HrDerby);
			FRow R;
			R.Cells = {PosKo[kbu::domain::PositionIndex(W.Pack().GetPlayer(Id).primaryPosition)], KbuToFString(W.Pack().GetPlayer(Id).nameKo), Then.IsValid() ? KbuToFString(W.Pack().GetTeam(Then).shortName) : FString(TEXT("-")),
				FString(Mvp && Mvp->player == Id ? TEXT("MVP ") : TEXT("")) + (Derby && Derby->player == Id ? TEXT("홈런 더비 우승") : TEXT(""))};
			R.Color = Ours(Then) ? KbuGold : KbuInk;
			R.Click = [this, Id] { OpenPlayer(Id); };
			Rows.Add(MoveTemp(R));
		}
		Sides->AddSlot().FillWidth(1.0f).Padding(I == 0 ? FMargin(0, 0, 10, 0) : FMargin(0))[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("%s   %d점%s"), *Named(I), Seen->runs[I], Seen->runs[I] > Seen->runs[1 - I] ? TEXT("   승리") : TEXT("")), 15, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("포지션"), 60}, {TEXT("선수"), 120}, {TEXT("구단"), 76}, {TEXT(""), 140}}, Rows, -1.0f, I == 0 ? TEXT("star0") : TEXT("star1"))])];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.36f).Padding(0, 0, 10, 0)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("역대 올스타전 (%s : %s)"), *Named(0), *Named(1)), 13, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("연도"), 56}, {TEXT("점수"), 70}, {TEXT("MVP"), 160}, {TEXT("홈런 더비"), 160}}, Years, -1.0f, TEXT("stars"))])]
		+ SHorizontalBox::Slot().FillWidth(0.64f)[Sides];
}

TSharedRef<SWidget> SKbuUi::Tournaments()
{
	const auto& W = World();
	const auto& St = W.State();
	const auto& Defs = W.LeagueSettings().tournaments;
	auto CupName = [&Defs](const std::string& Id)
	{
		const auto It = std::find_if(Defs.begin(), Defs.end(), [&Id](const auto& D) { return D.id == Id; });
		return KbuToFString(It != Defs.end() ? It->nameKo : Id);
	};
	const TCHAR* Medals[] = {TEXT("메달 없음"), TEXT("금메달"), TEXT("은메달"), TEXT("동메달")};
	// 다음 대회: 정해진 해마다 열린다
	TArray<FRow> Next;
	std::vector<std::pair<int32, const kbu::universe::TournamentDef*>> Coming;
	for (const auto& D : Defs)
	{
		int32 Year = FMath::Max(D.firstYear, St.date.Year());
		while ((Year - D.firstYear) % FMath::Max(D.cycleYears, 1) != 0 || kbu::calendar::Date::FromMmdd(Year, D.startMmdd) < St.date)
		{
			++Year;
		}
		Coming.emplace_back(Year * 10000 + D.startMmdd, &D);
	}
	std::sort(Coming.begin(), Coming.end());
	for (const auto& [When, D] : Coming)
	{
		FRow R;
		R.Cells = {FString::FromInt(When / 10000), FString::Printf(TEXT("%d월 %d일"), When / 100 % 100, When % 100), KbuToFString(D->nameKo), D->maxAge > 0 ? FString::Printf(TEXT("%d세까지, 나이 제한 없는 선수 %d명"), D->maxAge, D->overAgeSlots) : FString(TEXT("나이 제한 없음")), D->exemptionOnGold ? TEXT("금메달이면 병역 특례") : TEXT("")};
		Next.Add(MoveTemp(R));
	}
	const int32 N = static_cast<int32>(St.tournaments.size());
	CupIndex = CupIndex < 0 || CupIndex >= N ? N - 1 : CupIndex;
	TArray<FRow> Past;
	for (int32 I = N - 1; I >= 0; --I)
	{
		const auto& T = St.tournaments[I];
		FRow R;
		R.Cells = {FString::FromInt(T.year), CupName(T.id), FString::Printf(TEXT("%d승 %d패"), T.wins, T.losses), Medals[FMath::Clamp(T.medal, 0, 3)]};
		R.Color = T.medal == 1 ? KbuGold : KbuInk;
		R.bMark = I == CupIndex;
		R.Click = [this, I] { CupIndex = I; Session->Touch(); };
		Past.Add(MoveTemp(R));
	}
	TArray<FRow> Squad;
	if (N > 0)
	{
		const auto& T = St.tournaments[CupIndex];
		std::vector<PlayerId> List = T.roster;
		std::stable_sort(List.begin(), List.end(), [&W](PlayerId A, PlayerId B) { return kbu::domain::PositionIndex(W.Pack().GetPlayer(A).primaryPosition) < kbu::domain::PositionIndex(W.Pack().GetPlayer(B).primaryPosition); });
		for (const PlayerId Id : List)
		{
			const auto& P = St.people[Id.value];
			TeamId Then = P.org;
			for (const auto& S : P.history)
			{
				Then = S.year == T.year && S.team.IsValid() ? S.team : Then;
			}
			const TeamId Parent = Then.IsValid() && W.Pack().GetTeam(Then).parent.IsValid() ? W.Pack().GetTeam(Then).parent : Then;
			FRow R;
			R.Cells = {PosKo[kbu::domain::PositionIndex(W.Pack().GetPlayer(Id).primaryPosition)], KbuToFString(W.Pack().GetPlayer(Id).nameKo), Parent.IsValid() ? KbuToFString(W.Pack().GetTeam(Parent).shortName) : FString(TEXT("-")), FString::Printf(TEXT("%d세"), W.Age(Id, T.year))};
			R.Color = Ours(Parent) ? KbuGold : KbuInk;
			R.Click = [this, Id] { OpenPlayer(Id); };
			Squad.Add(MoveTemp(R));
		}
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(0, 0, 10, 0)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("다음 대회"), 13, KbuGold, true)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(120)[Table({{TEXT("연도"), 60}, {TEXT("시작"), 100}, {TEXT("대회"), 180}, {TEXT("나이"), 240}, {TEXT(""), 170}}, Next)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 6)[Text(N > 0 ? TEXT("지난 대회 (누르면 대표 선수를 봅니다)") : TEXT("아직 치른 대회가 없습니다"), 13, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("연도"), 60}, {TEXT("대회"), 200}, {TEXT("성적"), 110}, {TEXT("결과"), 110}}, Past, -1.0f, TEXT("cups"))])]
		+ SHorizontalBox::Slot().FillWidth(0.42f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(N > 0 ? FString::Printf(TEXT("%d %s 대표 선수"), St.tournaments[CupIndex].year, *CupName(St.tournaments[CupIndex].id)) : FString(TEXT("대표 선수")), 13, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("포지션"), 60}, {TEXT("선수"), 130}, {TEXT("구단"), 90}, {TEXT("나이"), 60}}, Squad, -1.0f, TEXT("squad"))])];
}

TSharedRef<SWidget> SKbuUi::HallOfFame()
{
	const auto& W = World();
	const auto& St = W.State();
	struct FStar
	{
		double War = 0.0;
		FRow Row;
	};
	TArray<FStar> Stars;
	for (std::size_t I = 0; I < St.people.size(); ++I)
	{
		const auto& P = St.people[I];
		if (!P.hallOfFame)
		{
			continue;
		}
		const PlayerId Id(static_cast<uint32>(I));
		const auto& Pl = W.Pack().GetPlayer(Id);
		FStar S;
		std::map<uint32, int32> Years; // 가장 오래 뛴 구단
		int32 G = 0, Hits = 0, Homers = 0, Wins = 0, Saves = 0, Strikeouts = 0;
		for (const auto& Y : P.history)
		{
			S.War += Y.war;
			if (Y.level == 0 && Y.team.IsValid())
			{
				++Years[Y.team.value];
				G += Y.g;
				Hits += Y.h;
				Homers += Y.hr;
				Wins += Y.w;
				Saves += Y.sv;
				Strikeouts += Y.so;
			}
		}
		const auto Long = std::max_element(Years.begin(), Years.end(), [](const auto& A, const auto& B) { return A.second < B.second; });
		const TeamId Club_ = Long != Years.end() ? TeamId(Long->first) : TeamId();
		S.Row.Cells = {KbuToFString(Pl.nameKo), Club_.IsValid() ? KbuToFString(W.Pack().GetTeam(Club_).shortName) : FString(TEXT("-")), PosKo[kbu::domain::PositionIndex(Pl.primaryPosition)], FString::FromInt(P.retiredYear), FString::Printf(TEXT("%.1f"), S.War),
			Pl.CanPitch() ? FString::Printf(TEXT("%d경기 %d승 %d세이브 %d탈삼진"), G, Wins, Saves, Strikeouts) : FString::Printf(TEXT("%d경기 %d안타 %d홈런"), G, Hits, Homers)};
		S.Row.Color = Ours(Club_) ? KbuGold : KbuInk;
		S.Row.Click = [this, Id] { OpenPlayer(Id); };
		Stars.Add(MoveTemp(S));
	}
	Stars.StableSort([](const FStar& A, const FStar& B) { return A.War > B.War; });
	TArray<FRow> Hall;
	for (FStar& S : Stars)
	{
		Hall.Add(MoveTemp(S.Row));
	}
	TArray<FRow> Numbers;
	for (const TeamId T : W.Pack().TopTeams())
	{
		const auto Kept = St.retiredNumbers.find(T.value);
		if (Kept == St.retiredNumbers.end())
		{
			continue;
		}
		for (const int32 Number : Kept->second)
		{
			PlayerId Who;
			FString Year = TEXT("-");
			// 같은 번호로 그 구단에서 은퇴한 선수 가운데 업적이 가장 큰 선수다 (번호는 은퇴한 뒤에도 남는다)
			double Best = -1.0;
			for (std::size_t I = 0; I < St.people.size(); ++I)
			{
				const auto& P = St.people[I];
				double War = 0.0;
				TeamId Last;
				for (const auto& Y : P.history)
				{
					War += Y.level == 0 && Y.team == T ? Y.war + 0.5 : 0.0;
					Last = Y.team.IsValid() && W.Pack().GetTeam(Y.team).parent.IsValid() ? W.Pack().GetTeam(Y.team).parent : Y.team;
				}
				if (P.status == kbu::universe::PlayerStatus::Retired && P.uniform == Number && Last == T && War > Best)
				{
					Best = War;
					Who = PlayerId(static_cast<uint32>(I));
					Year = FString::FromInt(P.retiredYear);
				}
			}
			FRow R;
			R.Cells = {KbuToFString(W.Pack().GetTeam(T).shortName), FString::Printf(TEXT("%d번"), Number), Who.IsValid() ? KbuToFString(W.Pack().GetPlayer(Who).nameKo) : FString(TEXT("-")), Year};
			R.bMark = Ours(T);
			if (Who.IsValid())
			{
				R.Click = [this, Who] { OpenPlayer(Who); };
			}
			Numbers.Add(MoveTemp(R));
		}
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(0, 0, 10, 0)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("명예의 전당"), 15, KbuGold, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("은퇴하고 %d년이 지난 선수 가운데 통산 WAR %.0f 이상이면 들어갑니다%s"), static_cast<int32>(W.Career().hofWaitYears), W.Career().hofWar, Hall.IsEmpty() ? TEXT(". 아직 들어간 선수가 없습니다") : TEXT("")), 12, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("선수"), 120}, {TEXT("구단"), 80}, {TEXT("포지션"), 60}, {TEXT("은퇴"), 60}, {TEXT("WAR"), 60}, {TEXT("1군 통산"), 320}}, Hall, -1.0f, TEXT("hall"))])]
		+ SHorizontalBox::Slot().FillWidth(0.38f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("영구결번"), 15, KbuGold, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(Numbers.IsEmpty() ? TEXT("아직 없습니다. 한 구단에서 큰 업적을 남긴 선수가 은퇴하면 생깁니다") : TEXT("이 번호는 그 구단에서 다시 쓰지 않습니다"), 12, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("구단"), 90}, {TEXT("번호"), 70}, {TEXT("선수"), 130}, {TEXT("연도"), 70}}, Numbers, -1.0f, TEXT("numbers"))])];
}

TSharedRef<SWidget> SKbuUi::Seasons()
{	using kbu::universe::AwardType;
	const auto& W = World();
	const auto& St = W.State();
	std::map<int32, const kbu::universe::SeasonArchive*> Years;
	for (const auto& A : St.awards)
	{
		if (A.league == 0)
		{
			Years.emplace(A.year, nullptr);
		}
	}
	for (const auto& A : St.archives)
	{
		if (A.league == 0)
		{
			Years[A.year] = &A;
		}
	}
	if (Years.empty())
	{
		return Card(Text(TEXT("첫 시즌이 끝나면 우승팀과 수상자가 여기에 쌓입니다"), 13, KbuDim));
	}
	if (!Years.count(HonorYear))
	{
		HonorYear = Years.rbegin()->first;
	}
	auto Short = [&W](TeamId T) { return T.IsValid() ? KbuToFString(W.Pack().GetTeam(T).shortName) : FString(TEXT("-")); };
	auto Who = [&W](PlayerId Id) { return Id.IsValid() ? KbuToFString(W.Pack().GetPlayer(Id).nameKo) : FString(TEXT("-")); };
	auto Winner = [&](int32 Year, AwardType Type)
	{
		for (const auto& A : St.awards)
		{
			if (A.year == Year && A.league == 0 && A.type == Type)
			{
				return Who(A.player) + TEXT(" (") + Short(A.team) + TEXT(")");
			}
		}
		return FString(TEXT("-"));
	};
	TArray<FRow> List;
	for (auto It = Years.rbegin(); It != Years.rend(); ++It)
	{
		const auto* A = It->second;
		FRow R;
		R.Cells = {FString::FromInt(It->first), A ? Short(A->champion) : FString(TEXT("진행 중")), A && !A->standings.empty() ? Short(A->standings.front().team) : FString(TEXT("-")), Winner(It->first, AwardType::Mvp), Winner(It->first, AwardType::Rookie)};
		R.bMark = It->first == HonorYear;
		R.Click = [this, Y = It->first] { HonorYear = Y; Session->Touch(); };
		List.Add(MoveTemp(R));
	}
	const std::map<std::string, const TCHAR*> Spots = {{"P", TEXT("투수")}, {"C", TEXT("포수")}, {"1B", TEXT("1루수")}, {"2B", TEXT("2루수")}, {"3B", TEXT("3루수")}, {"SS", TEXT("유격수")}, {"OF", TEXT("외야수")},
		{"LF", TEXT("좌익수")}, {"CF", TEXT("중견수")}, {"RF", TEXT("우익수")}, {"DH", TEXT("지명타자")}};
	TArray<FRow> Prizes;
	for (const AwardType Type : {AwardType::Mvp, AwardType::Rookie, AwardType::KsMvp, AwardType::AllStarMvp, AwardType::HrDerby, AwardType::Title, AwardType::GoldenGlove, AwardType::Defense})
	{
		for (const auto& A : St.awards)
		{
			if (A.year != HonorYear || A.league != 0 || A.type != Type)
			{
				continue;
			}
			const auto Spot = Spots.find(A.key);
			const FString Part = Type == AwardType::Title ? KbuToFString(std::string(kbu::universe::TitleKo(A.key))) : Spot != Spots.end() ? FString(Spot->second) : FString();
			FString Value;
			if (Type == AwardType::Title)
			{
				const bool bRate = A.key == "avg" || A.key == "obp" || A.key == "slg" || A.key == "wpct";
				Value = bRate ? FString::Printf(TEXT("%.3f"), A.value) : A.key == "era" ? FString::Printf(TEXT("%.2f"), A.value) : FString::Printf(TEXT("%.0f"), A.value);
			}
			else if (Type == AwardType::Mvp || Type == AwardType::Rookie)
			{
				Value = FString::Printf(TEXT("WAR %.1f"), A.value);
			}
			FRow R;
			R.Cells = {KbuToFString(std::string(kbu::universe::AwardTypeKo(Type))) + (Part.IsEmpty() ? FString() : TEXT(" ") + Part), Who(A.player), Short(A.team), Value};
			R.bMark = A.team == Session->Franchise()->Team();
			if (A.player.IsValid())
			{
				R.Click = [this, Id = A.player] { OpenPlayer(Id); };
			}
			Prizes.Add(MoveTemp(R));
		}
	}
	TSharedRef<SVerticalBox> Mid = SNew(SVerticalBox);
	const auto* Season = Years[HonorYear];
	TArray<FRow> Table1;
	TArray<FRow> Table2;
	if (Season)
	{
		for (const auto& R : Season->standings)
		{
			FRow Row;
			Row.Cells = {FString::FromInt(R.displayRank), Short(R.team), FString::FromInt(R.wins), FString::FromInt(R.losses), FString::FromInt(R.ties), FString::Printf(TEXT("%.3f"), R.pct), FString::Printf(TEXT("%.1f"), R.gamesBehind)};
			Row.bMark = R.team == Session->Franchise()->Team();
			Table1.Add(MoveTemp(Row));
		}
		const auto& Rounds = W.Pack().leagues[0].postseason.rounds;
		for (std::size_t I = 0; I < Season->series.size() && I < Rounds.size(); ++I)
		{
			const auto& X = Season->series[I];
			if (!X.done)
			{
				continue;
			}
			const bool bHigh = X.winner == X.higher;
			FRow Row;
			// 위 순위 구단이 안고 시작한 승수는 빼고 실제 경기 결과만 적는다
			const int32 High = X.winsHigher - Rounds[I].higherStartWins;
			Row.Cells = {KbuToFString(Rounds[I].nameKo), Short(X.winner) + TEXT(" 승"), FString::Printf(TEXT("%d : %d"), bHigh ? High : X.winsLower, bHigh ? X.winsLower : High), Short(bHigh ? X.lower : X.higher)};
			Table2.Add(MoveTemp(Row));
		}
	}
	Mid->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("%d 정규시즌"), HonorYear), 13, KbuGold, true)];
	Mid->AddSlot().FillHeight(0.64f)[Table({{TEXT("순위"), 50}, {TEXT("구단"), 80}, {TEXT("승"), 46}, {TEXT("패"), 46}, {TEXT("무"), 40}, {TEXT("승률"), 64}, {TEXT("게임차"), 64}}, Table1)];
	Mid->AddSlot().AutoHeight().Padding(0, 10, 0, 6)[Text(TEXT("포스트시즌"), 13, KbuGold, true)];
	Mid->AddSlot().FillHeight(0.36f)[Table({{TEXT("시리즈"), 140}, {TEXT("결과"), 90}, {TEXT(""), 60}, {TEXT("상대"), 80}}, Table2)];
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.36f).Padding(0, 0, 10, 0)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("역대 시즌 (누르면 그해를 봅니다)"), 13, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("연도"), 56}, {TEXT("우승"), 76}, {TEXT("정규 1위"), 76}, {TEXT("MVP"), 160}, {TEXT("신인상"), 160}}, List, -1.0f, TEXT("honors"))])]
		+ SHorizontalBox::Slot().FillWidth(0.28f).Padding(0, 0, 10, 0)[Card(Mid)]
		+ SHorizontalBox::Slot().FillWidth(0.36f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Text(FString::Printf(TEXT("%d 수상자"), HonorYear), 13, KbuGold, true)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("상"), 180}, {TEXT("선수"), 150}, {TEXT("구단"), 76}, {TEXT("기록"), 90}}, Prizes, -1.0f, TEXT("prizes"))])];
}

// ---------------------------------------------------------------- 살림·코치

TSharedRef<SWidget> SKbuUi::Office()
{
	using namespace kbu::universe;
	const auto& W = World();
	const TeamId Team = Session->Franchise()->Team();
	const int32 Year = W.State().date.Year();
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Text(TEXT("구단 살림"), 13, KbuGold, true)];
	if (const TeamFinance* Purse = W.Finance(Team))
	{
		Left->AddSlot().AutoHeight()[Text(FString::Printf(TEXT("남은 돈 %s     인기도 %.0f / 100     단장 성향 %s"), *MoneyText(Purse->balance), Purse->popularity, *KbuToFString(std::string(GmStyleKo(Purse->style)))), 13)];
		Left->AddSlot().AutoHeight().Padding(0, 4)[Text(FString::Printf(TEXT("연봉 예산 %s     올해 연봉 %s     샐러리캡 산정액 %s / 상한 %s"), *MoneyText(Purse->budget), *MoneyText(W.Payroll(Team, Year)), *MoneyText(W.CapPayroll(Team, Year)), *MoneyText(W.CapUpper(Year))), 12, KbuDim)];
		std::vector<const SeasonLedger*> Books;
		// 시즌이 끝나 장부를 넘긴 뒤에는 올해 장부가 지난 시즌 쪽에도 있을 수 있다
		if (Purse->history.empty() || Purse->history.back().year != Purse->current.year)
		{
			Books.push_back(&Purse->current);
		}
		for (auto It = Purse->history.rbegin(); It != Purse->history.rend() && Books.size() < 4; ++It)
		{
			Books.push_back(&*It);
		}
		TArray<FColumn> Columns = {{TEXT("항목"), 170}};
		for (const SeasonLedger* B : Books)
		{
			Columns.Add({B == &Purse->current ? FString::Printf(TEXT("%d (지금까지)"), B->year) : FString::FromInt(B->year), 150});
		}
		TArray<FRow> Rows;
		auto Line = [&](const FString& Name, TFunction<FString(const SeasonLedger&)> Value, const FLinearColor& Color)
		{
			FRow R;
			R.Cells.Add(Name);
			for (const SeasonLedger* B : Books)
			{
				R.Cells.Add(Value(*B));
			}
			R.Color = Color;
			Rows.Add(MoveTemp(R));
		};
		for (const bool bIn : {true, false})
		{
			Line(bIn ? TEXT("수입") : TEXT("지출"), [bIn](const SeasonLedger& B)
				{
					Money Sum = 0;
					for (const Money V : B.sum)
					{
						Sum += (V > 0) == bIn ? V : 0;
					}
					return MoneyText(Sum);
				}, bIn ? KbuGood : KbuBad);
			for (std::size_t I = 0; I < kLedgerCatCount; ++I)
			{
				const bool bHere = std::any_of(Books.begin(), Books.end(), [I, bIn](const SeasonLedger* B) { return B->sum[I] != 0 && (B->sum[I] > 0) == bIn; });
				if (bHere)
				{
					Line(TEXT("   ") + KbuToFString(std::string(LedgerCatKo(static_cast<LedgerCat>(I)))), [I, bIn](const SeasonLedger& B) { return B.sum[I] != 0 && (B.sum[I] > 0) == bIn ? MoneyText(B.sum[I]) : FString(TEXT("-")); }, KbuInk);
				}
			}
		}
		Line(TEXT("손익"), [](const SeasonLedger& B) { return MoneyText(B.Net()); }, KbuGold);
		Line(TEXT("홈 관중"), [](const SeasonLedger& B) { return B.homeGames > 0 ? FString::Printf(TEXT("%s명 (%d경기)"), *FString::FormatAsNumber(static_cast<int32>(B.attendance)), B.homeGames) : FString(TEXT("-")); }, KbuDim);
		Line(TEXT("경기당 관중"), [](const SeasonLedger& B) { return B.homeGames > 0 ? FString::Printf(TEXT("%s명"), *FString::FormatAsNumber(static_cast<int32>(B.attendance / B.homeGames))) : FString(TEXT("-")); }, KbuDim);
		Left->AddSlot().FillHeight(1.0f).Padding(0, 8, 0, 0)[Table(Columns, Rows, -1.0f, TEXT("ledger"))];
	}
	std::vector<const Staff*> Crew;
	for (const Staff& S : W.State().staff)
	{
		if (S.team == Team && !S.retired)
		{
			Crew.push_back(&S);
		}
	}
	std::sort(Crew.begin(), Crew.end(), [](const Staff* A, const Staff* B) { return A->role != B->role ? A->role < B->role : A->id < B->id; });
	TArray<FRow> Rows;
	for (const Staff* S : Crew)
	{
		FRow R;
		R.Cells = {KbuToFString(std::string(StaffRoleKo(S->role))), KbuToFString(S->name), FString::FromInt(Year - S->birthYear), FString::FromInt(S->teaching), FString::FromInt(S->tactics), FString::FromInt(S->medical), FString::FromInt(S->evaluation),
			S->contractUntil > 0 ? FString::Printf(TEXT("%d년까지"), S->contractUntil) : TEXT("-")};
		if (S->formerPlayer.IsValid())
		{
			R.Click = [this, Id = S->formerPlayer] { OpenPlayer(Id); };
		}
		Rows.Add(MoveTemp(R));
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(0, 0, 10, 0)[Card(Left)]
		+ SHorizontalBox::Slot().FillWidth(0.42f)[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)[Text(TEXT("코치진"), 13, KbuGold, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Text(TEXT("코치 선임과 재계약은 구단이 알아서 합니다. 지도는 성장, 의무는 회복, 평가는 스카우트 정확도에 쓰입니다"), 11, KbuDim)]
			+ SVerticalBox::Slot().FillHeight(1.0f)[Table({{TEXT("역할"), 130}, {TEXT("이름"), 90}, {TEXT("나이"), 50}, {TEXT("지도"), 50}, {TEXT("전술"), 50}, {TEXT("의무"), 50}, {TEXT("평가"), 50}, {TEXT("계약"), 100}}, Rows)])];
}

// ---------------------------------------------------------------- 화면 확인용 자동 누르기
// 파일 한 줄에 단추 하나. "#2 이름" 은 같은 이름 중 세 번째, "~글자" 는 표의 줄, "*글자" 는 그 글자가 든 단추, "!shot 이름" 은 캡처, "!wait" 는 시즌 진행이 끝날 때까지.

namespace
{
bool FindLabel(const TSharedRef<SWidget>& At, const FString& Label, const TCHAR* Holder, int32& Skip, TArray<TSharedRef<SWidget>>& Path)
{
	Path.Add(At);
	if (At->GetType() == TEXT("STextBlock"))
	{
		const FString Text = StaticCastSharedRef<STextBlock>(At)->GetText().ToString();
		const bool bSame = Label.StartsWith(TEXT("*")) ? Text.Contains(Label.Mid(1)) : Text == Label;
		if (bSame && Path.ContainsByPredicate([Holder](const TSharedRef<SWidget>& W) { return W->GetType() == Holder; }) && Skip-- == 0)
		{
			return true;
		}
	}
	FChildren* Children = At->GetAllChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (FindLabel(Children->GetChildAt(I), Label, Holder, Skip, Path))
		{
			return true;
		}
	}
	Path.Pop();
	return false;
}
} // namespace

void SKbuUi::RunClicks()
{
	auto Log = [](const FString& S) { UE_LOG(LogTemp, Display, TEXT("[누르기] %s"), *S); };
	const FString Said = Session->Message.IsEmpty() && Session->Franchise() ? Session->Franchise()->Status() : Session->Message;
	if (Said != ClickSaid)
	{
		ClickSaid = Said;
		Log(TEXT("   → ") + Said);
	}
	if (++ClickWait < 12)
	{
		return;
	}
	FString Line = Clicks[0].TrimStartAndEnd();
	auto Next = [this] { Clicks.RemoveAt(0); ClickWait = 0; };
	if (Line.IsEmpty())
	{
		Next();
		return;
	}
	if (Line == TEXT("!wait"))
	{
		if (!Session->Franchise() || !Session->Franchise()->Advancing())
		{
			Next();
		}
		return;
	}
	if (Line == TEXT("!quit"))
	{
		FPlatformMisc::RequestExit(false);
		Next();
		return;
	}
	if (Line.RemoveFromStart(TEXT("!shot ")))
	{
		FString Dir;
		FParse::Value(FCommandLine::Get(), TEXT("KbuShotDir="), Dir);
		FScreenshotRequest::RequestScreenshot(Dir / Line + TEXT(".png"), true, false);
		Next();
		return;
	}
	if (Line.StartsWith(TEXT("!drill "))) // 연습을 타자 N명까지 AI 추천대로 진행
	{
		const auto Hands = Session->Input();
		if (!Session->Practicing() || !Hands || Session->PracticeScore().Batters >= FCString::Atoi(*Line.Mid(7)))
		{
			const FKbuPracticeScore S = Session->PracticeScore();
			Log(FString::Printf(TEXT("연습 %d번째 묶음, 타자 %d 투구 %d 삼진 %d 볼넷 %d 안타 %d"), Session->PracticeRound(), S.Batters, S.Pitches, S.Strikeouts, S.Walks, S.Hits));
			Next();
			return;
		}
		Session->Speed = 8.0f;
		if (!Hands->Prompt().Title.IsEmpty())
		{
			Hands->Press(Hands->Prompt().Options.IsEmpty() ? EKbuButton::Ai : EKbuButton::Confirm);
		}
		return;
	}
	if (Line.RemoveFromStart(TEXT("!find ")) && WantBox)
	{
		WantBox->SetText(FText::FromString(Line));
		Log(TEXT("찾기 ") + Line);
		Next();
		return;
	}
	if (Line.RemoveFromStart(TEXT("!room ")))
	{
		RoomName = Line; // 과거 기록실의 이름 찾기
		Session->Touch();
		Log(TEXT("기록실에서 찾기 ") + Line);
		Next();
		return;
	}
	const bool bRow = Line.RemoveFromStart(TEXT("~"));
	int32 Skip = 0;
	if (Line.StartsWith(TEXT("#")))
	{
		FString Count;
		Line.RightChopInline(1);
		Line.Split(TEXT(" "), &Count, &Line);
		Skip = FCString::Atoi(*Count);
	}
	TArray<TSharedRef<SWidget>> Path;
	TSharedPtr<SWidget> Hit;
	const TCHAR* Holder = bRow ? TEXT("SBorder") : TEXT("SButton");
	if (FindLabel(Body.ToSharedRef(), Line, Holder, Skip, Path))
	{
		for (int32 I = Path.Num() - 1; I >= 0 && !Hit; --I)
		{
			Hit = Path[I]->GetType() == Holder ? Path[I].ToSharedPtr() : nullptr;
		}
	}
	const FGeometry Geo = Hit ? Hit->GetTickSpaceGeometry() : FGeometry();
	const FVector2D Pos = Geo.LocalToAbsolute(Geo.GetLocalSize() * 0.5);
	// 화면과 목록 칸 안에 들어와 있어야 누를 수 있다
	bool bReach = Hit && Geo.GetLocalSize().X > 1.0 && Body->GetTickSpaceGeometry().IsUnderLocation(Pos);
	for (const TSharedRef<SWidget>& W : Path)
	{
		bReach &= W->GetType() != TEXT("SScrollBox") || W->GetTickSpaceGeometry().IsUnderLocation(Pos);
	}
	if (!bReach)
	{
		for (int32 I = Path.Num() - 1; Hit && I >= 0; --I)
		{
			if (Path[I]->GetType() == TEXT("SScrollBox")) // 목록 밖이면 보이게 옮기고 다음 프레임에 다시
			{
				StaticCastSharedRef<SScrollBox>(Path[I])->ScrollDescendantIntoView(Hit, false, EDescendantScrollDestination::Center);
				break;
			}
		}
		if (ClickWait > 120)
		{
			Log((Hit ? TEXT("실패(가려짐): ") : TEXT("실패(없음): ")) + Line);
			Next();
		}
		return;
	}
	Log(Line);
	const FPointerEvent Event(0, Pos, Pos, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0.0f, FModifierKeysState());
	if (!bRow)
	{
		StaticCastSharedRef<SButton>(Hit.ToSharedRef())->SetClickMethod(EButtonClickMethod::MouseDown);
	}
	Next(); // 누르면 화면이 바뀌므로 먼저 넘긴다
	Hit->OnMouseButtonDown(Geo, Event);
}
// ---------------------------------------------------------------- 경기
TSharedRef<SWidget> SKbuUi::Game()
{
	UKbuSession* S = Session;
	const auto Match = S->Match();
	if (!Match)
	{
		return SNullWidget::NullWidget;
	}
	const auto Setup = Match->Setup();
	auto Board = [S]() -> const FKbuBoard&
	{
		static const FKbuBoard Empty;
		return S->Match() ? S->Match()->Replay().Board() : Empty;
	};
	auto TeamLine = [&](TeamId T, int32 I)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(6)[SNew(SImage).Image(White()).ColorAndOpacity(TeamColor(T))]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(7, 0, 0, 0)[Badge(T, 29)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(76).Padding(FMargin(10, 3))[Text(KbuToFString(Match->Pack().GetTeam(T).shortName), 15, KbuInk, true)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(34).HAlign(HAlign_Center)[Live([Board, I] { return FString::FromInt(Board().Score[I]); }, 17, KbuInk, true)]];
	};
	auto Lamp = [](TFunction<bool()> On, const FLinearColor& C)
	{
		return SNew(SBox).WidthOverride(11).HeightOverride(11)[SNew(SImage).Image(Round()).ColorAndOpacity_Lambda([On = MoveTemp(On), C] { return On() ? C : FLinearColor(0.1f, 0.12f, 0.15f); })];
	};
	auto Lamps = [&](const TCHAR* Name, int32 N, int32 FKbuBoard::* Count, const FLinearColor& C)
	{
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(16)[Text(Name, 10, KbuDim, true)]];
		for (int32 I = 0; I < N; ++I)
		{
			Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(2, 1)[Lamp([Board, Count, I] { return Board().*Count > I; }, C)];
		}
		return Box;
	};
	auto BaseLamp = [&](int32 B) { return Lamp([Board, B] { return Board().Bases[B].IsValid(); }, KbuGold); };
	auto Name = [S](PlayerId Id) { return S->Match() && Id.IsValid() ? KbuToFString(S->Match()->Pack().GetPlayer(Id).nameKo) : FString(); };

	TSharedRef<SWidget> Bug = Card(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[TeamLine(Setup.away.team, 0)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[TeamLine(Setup.home.team, 1)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Live([Board] { return FString::Printf(TEXT("%d회%s"), Board().Inning, Board().bTop ? TEXT("초") : TEXT("말")); }, 13, KbuInk, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[BaseLamp(1)]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[BaseLamp(2)]
					+ SHorizontalBox::Slot().AutoWidth()[BaseLamp(0)]]]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Lamps(TEXT("B"), 3, &FKbuBoard::Balls, KbuGood)]
			+ SVerticalBox::Slot().AutoHeight()[Lamps(TEXT("S"), 2, &FKbuBoard::Strikes, KbuGold)]
			+ SVerticalBox::Slot().AutoHeight()[Lamps(TEXT("O"), 2, &FKbuBoard::Outs, KbuBad)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 4, 0)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Live([Board, Name] { return TEXT("투  ") + Name(Board().Pitcher); }, 12)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Live([Board, Name] { return TEXT("타  ") + Name(Board().Batter); }, 12)]], KbuGlass, FMargin(6));

	TSharedRef<SHorizontalBox> Tools = SNew(SHorizontalBox);
	for (const float Rate : {1.0f, 2.0f, 4.0f})
	{
		Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(FString::Printf(TEXT("%.0f배속"), Rate), [S, Rate] { S->Speed = Rate; S->Touch(); }, S->Speed == Rate, 11)];
	}
	Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("다시보기"), [S] { if (S->Match()) { S->PlayClip(S->Match()->LastPlayPitch(), TEXT("직전 타석")); } }, false, 11)];
	Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("다음 타석"), [S] { S->SkipPlateAppearance(); }, false, 11)];
	if (S->Human() && !S->Practicing())
	{
		Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("작전 (Tab)"), [S] { if (S->Input()) { S->Input()->Press(EKbuButton::Menu); } }, false, 11)];
		Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("멈춤 (P)"), [S] { if (S->Input()) { S->Input()->Press(EKbuButton::Pause); } }, false, 11)];
	}
	if (S->Practicing())
	{
		Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("기록 지우기"), [S] { S->ResetPractice(); }, false, 11)];
	}
	else
	{
		Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("AI 에게 맡기기"), [S] { S->DelegateRest(); }, false, 11)];
	}
	Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(TEXT("조작 안내"), [this] { ShowHelp(true); }, false, 11)];
	Tools->AddSlot().AutoWidth().Padding(2, 0)[Press(S->Practicing() ? TEXT("연습 끝내기") : TEXT("나가기"), [S] { S->LeaveMatch(); }, false, 11)];
	TSharedRef<SVerticalBox> Corner = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Tools];
	if (S->Practicing())
	{
		Corner->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8)[PracticeCard()];
	}

	TSharedRef<SWidget> Left = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Bug]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 0)[SNew(SBox).Visibility_Lambda([this] { return PlayerLine(true).IsEmpty() && PlayerLine(false).IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Live([this] { return PlayerLine(true); }, 11)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Live([this] { return PlayerLine(false); }, 11)], KbuGlass, FMargin(10, 5))]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 0)[SNew(SBox).Visibility_Lambda([this] { return PitchText().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[Card(Live([this] { return PitchText(); }, 12), KbuGlass, FMargin(10, 4))]];
	auto Prompt = [S] { return S->Input() ? S->Input()->Prompt() : FKbuPrompt(); };
	// 이닝 교대와 홈런 자막: 큰 글, 작은 글
	auto Banner = [S, Name](bool bBig) -> FString
	{
		const FKbuReplay* Stage = S->Stage();
		if (!Stage || !S->Match())
		{
			return FString();
		}
		const FKbuBoard& B = Stage->Board();
		const auto& Pack = S->Match()->Pack();
		const auto Teams = S->Match()->Setup();
		auto Short = [&Pack](TeamId T) { return KbuToFString(Pack.GetTeam(T).shortName); };
		if (Stage->InningBreak())
		{
			if (Stage->SceneIsCut())
			{
				return bBig ? FString::Printf(TEXT("%d회%s  %s 공격"), B.Inning, B.bTop ? TEXT("초") : TEXT("말"), *Short(B.bTop ? Teams.away.team : Teams.home.team))
					: FString::Printf(TEXT("%s %d : %d %s"), *Short(Teams.away.team), B.Score[0], B.Score[1], *Short(Teams.home.team));
			}
			return bBig ? FString::Printf(TEXT("%d회%s 종료"), B.Inning, B.bTop ? TEXT("초") : TEXT("말")) : FString::Printf(TEXT("%s %d : %d %s"), *Short(Teams.away.team), B.Score[0], B.Score[1], *Short(Teams.home.team));
		}
		const auto* Play = Stage->Play();
		const double Since = Stage->SceneClock() - Stage->BallEndSec();
		if (Play && Play->homeRun && Since > -0.2 && Since < 5.0)
		{
			if (bBig)
			{
				return Play->runners.size() >= 4 ? TEXT("만루 홈런!") : TEXT("홈런!");
			}
			const auto& Log = Stage->ShownEvents();
			const auto Hit = std::find_if(Log.rbegin(), Log.rend(), [](const GameEvent& E) { return E.type == EventType::BattedBall; });
			const double Far = Hit == Log.rend() ? 0.0 : FMath::Sqrt(FMath::Square(std::get<BattedBallData>(Hit->data).landingX) + FMath::Square(std::get<BattedBallData>(Hit->data).landingY)) / 100.0;
			return FString::Printf(TEXT("%s  %d점  비거리 %.0fm"), *Name(B.Batter), static_cast<int32>(Play->runners.size()), Far);
		}
		return FString();
	};
	// 자막 위의 로고: 새로 공격하는 팀, 홈런을 친 팀
	const FSlateBrush* Marks[2] = {Logo(Setup.away.team, true), Logo(Setup.home.team, true)};
	auto Batting = [S, Banner, Away_ = Marks[0], Home_ = Marks[1]]() -> const FSlateBrush*
	{
		const FKbuReplay* Stage = S->Stage();
		return !Stage || Banner(true).IsEmpty() || (Stage->InningBreak() && !Stage->SceneIsCut()) ? nullptr : Stage->Board().bTop ? Away_ : Home_;
	};
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 130, 0, 0)[SNew(SBox).Visibility_Lambda([Banner] { return Banner(true).IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(96).HeightOverride(70).Visibility_Lambda([Batting] { return Batting() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })[SNew(SImage).Image_Lambda([Batting] { return Batting(); })]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Live([Banner] { return Banner(true); }, 34, KbuGold, true)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[Live([Banner] { return Banner(false); }, 17, KbuInk, true)], KbuGlass, FMargin(44, 14))]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(20)[Left]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(20)[Corner]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(20)[SNew(SBox).WidthOverride(330)[Card(
			SNew(STextBlock).Text_Lambda([this] { return FText::FromString(LogText); }).Font(Font(11)).ColorAndOpacity(KbuInk).AutoWrapText(true), KbuGlass, FMargin(12, 8))]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(350, 20, 350, 62)[SNew(SBox).Visibility_Lambda([Prompt] { return Prompt().Title.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })[Card(
			SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Live([Prompt] { return Prompt().Title; }, 14, KbuGold, true)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)[SNew(STextBlock)
					.Text_Lambda([Prompt] { return FText::FromString(FString::Join(Prompt().Lines, TEXT("\n"))); })
					.Font(Font(11)).ColorAndOpacity(KbuInk).Justification(ETextJustify::Center).AutoWrapText(true)], KbuGlass, FMargin(16, 8))]]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(20)[SNew(SBox).WidthOverride(380).MaxDesiredHeight(430)
			.Visibility_Lambda([Prompt] { return Prompt().Options.IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })[Card(
				SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(OptionBox, SVerticalBox)], KbuGlass, FMargin(8))]];
}

FString SKbuUi::PlayerLine(bool bPitcher) const
{
	using namespace kbu::domain;
	const FKbuReplay* Stage = Session->Stage();
	if (!Stage || !Session->Match())
	{
		return FString();
	}
	const PlayerId Id = bPitcher ? Stage->Board().Pitcher : Stage->Board().Batter;
	if (!Id.IsValid())
	{
		return FString();
	}
	const auto& Pl = Session->Match()->Pack().GetPlayer(Id);
	const auto& Rival = bPitcher ? Stage->Board().Batter : Stage->Board().Pitcher;
	// 시즌 기록은 구단 운영에만 있다 (어제까지의 기록)
	const auto Mine = Session->Franchise();
	const auto* Year = Mine ? Mine->Report().Find(Id) : nullptr;
	auto Rate = [](double V) { return V >= 1.0 ? FString::Printf(TEXT("%.3f"), V) : FString::Printf(TEXT("%.3f"), V).RightChop(1); };
	if (bPitcher)
	{
		FString Out = FString::Printf(TEXT("%s  %s투"), *KbuToFString(Pl.nameKo), Pl.throws == Hand::Left ? TEXT("좌") : TEXT("우"));
		if (const auto* L = Stage->Today().FindPitcher(Id))
		{
			Out += FString::Printf(TEXT("   오늘 %d구 %d%s이닝 %d피안타 %d탈삼진 %d실점"), L->pitches, L->outs / 3, L->outs % 3 == 0 ? TEXT("") : L->outs % 3 == 1 ? TEXT("⅓") : TEXT("⅔"), L->h, L->so, L->r);
		}
		if (Year && Year->pit.bf > 0)
		{
			Out += FString::Printf(TEXT("   시즌 %d승 %d패 %d세이브 평균자책 %.2f"), Year->pit.w, Year->pit.l, Year->pit.sv, Year->pit.Era());
		}
		return Out;
	}
	const bool bLefty = Rival.IsValid() && Session->Match()->Pack().GetPlayer(Rival).throws == Hand::Left;
	FString Out = FString::Printf(TEXT("%s  %s타"), *KbuToFString(Pl.nameKo), Pl.bats == BatSide::Left ? TEXT("좌") : Pl.bats == BatSide::Switch ? TEXT("양") : TEXT("우"));
	if (const auto* L = Stage->Today().FindBatter(Id); L && L->pa > 0)
	{
		Out += FString::Printf(TEXT("   오늘 %d타수 %d안타"), L->ab, L->h);
		Out += L->hr > 0 ? FString::Printf(TEXT(" %d홈런"), L->hr) : FString();
		Out += L->bb + L->hbp > 0 ? FString::Printf(TEXT(" %d사사구"), L->bb + L->hbp) : FString();
	}
	if (Year && Year->bat.pa > 0)
	{
		Out += FString::Printf(TEXT("   시즌 %s %d홈런 %d타점"), *Rate(Year->bat.Avg()), Year->bat.hr, Year->bat.rbi);
		const auto& Split = Year->batSplits[static_cast<std::size_t>(bLefty ? kbu::stats::Split::VsLeft : kbu::stats::Split::VsRight)];
		const auto& Clutch = Year->batSplits[static_cast<std::size_t>(kbu::stats::Split::RunnersInScoringPosition)];
		Out += Split.ab > 0 ? FString::Printf(TEXT("   %s투수 상대 %s"), bLefty ? TEXT("좌") : TEXT("우"), *Rate(Split.Avg())) : FString();
		const bool bChance = Stage->Board().Bases[1].IsValid() || Stage->Board().Bases[2].IsValid();
		Out += bChance && Clutch.ab > 0 ? FString::Printf(TEXT("   득점권 %s"), *Rate(Clutch.Avg())) : FString();
	}
	return Out;
}

FString SKbuUi::PitchText() const
{
	const FKbuReplay* Stage = Session->Stage();
	if (!Stage)
	{
		return FString();
	}
	const auto& Log = Stage->ShownEvents();
	for (auto It = Log.rbegin(); It != Log.rend() && It->type != EventType::InningStart; ++It)
	{
		if (It->type == EventType::PitchThrown)
		{
			const TCHAR* Names[] = {TEXT("볼"), TEXT("스트라이크"), TEXT("헛스윙"), TEXT("파울"), TEXT("파울팁"), TEXT("번트 파울"), TEXT("몸에 맞는 공"), TEXT("타격")};
			const auto& D = std::get<PitchThrownData>(It->data);
			const auto Call = It->seq == Stage->PitchSeq() ? Stage->Call() : std::nullopt;
			return FString::Printf(TEXT("%s  %.0fkm/h  %s"), *KbuToFString(Session->Match()->Pack().pitchTypes[D.pitchType].nameKo), D.speedKmh, Call ? Names[static_cast<int32>(*Call)] : TEXT(""));
		}
	}
	return FString();
}

TSharedRef<SWidget> SKbuUi::ClipBar()
{
	UKbuSession* S = Session;
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(20)[Card(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("다시보기"), 15, KbuGold, true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0)[Text(S->ClipLabel, 13)], KbuGlass)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(20)[Press(TEXT("닫기 (아무 키)"), [S] { S->StopClip(); })];
}

void SKbuUi::UpdateOptions()
{
	const auto Hands = Session->Input();
	if (!OptionBox || !Hands)
	{
		return;
	}
	const FKbuPrompt& P = Hands->Prompt();
	if (P.Options == ShownOptions && P.Selected == ShownSelected)
	{
		return;
	}
	ShownOptions = P.Options;
	ShownSelected = P.Selected;
	OptionBox->ClearChildren();
	for (int32 I = 0; I < ShownOptions.Num(); ++I)
	{
		OptionBox->AddSlot().AutoHeight().Padding(0, 1)[Press(ShownOptions[I], [this, I] { if (Session->Input()) { Session->Input()->Choose(I); } }, I == ShownSelected, 11)];
	}
}

void SKbuUi::UpdateLog()
{
	const auto& Log = Session->Match()->Replay().ShownEvents();
	if (Log.size() == LogEvents || (Session->Match()->Replay().PlayRunning() && LogEvents > 0)) // 플레이가 끝나기 전에 결과를 알리지 않는다
	{
		return;
	}
	LogEvents = Log.size();
	// 이번 이닝만 문장으로 바꿔 마지막 몇 줄을 보여 준다
	std::size_t From = Log.size();
	while (From > 0 && Log[From - 1].type != EventType::InningStart)
	{
		--From;
	}
	From = From > 0 ? From - 1 : 0;
	TArray<FString> Lines;
	std::vector<GameEvent> Part(Log.begin() + static_cast<std::ptrdiff_t>(From), Log.end());
	if (From > 0)
	{
		Part.insert(Part.begin(), Log.front()); // 팀 이름은 경기 시작 이벤트에 있다
	}
	if (Part.front().type != EventType::GameStart)
	{
		return;
	}
	KbuToFString(RenderTextLog(Session->Match()->Pack(), Part)).ParseIntoArrayLines(Lines);
	const int32 Keep = FMath::Min(8, Lines.Num());
	Lines.RemoveAt(0, Lines.Num() - Keep);
	for (FString& L : Lines)
	{
		L.TrimStartAndEndInline();
	}
	LogText = FString::Join(Lines, TEXT("\n"));
}

TSharedRef<SWidget> SKbuUi::GameResult()
{
	UKbuSession* S = Session;
	const auto Match = S->Match();
	const BoxScore Box = BuildBoxScore(Match->Replay().ShownEvents());
	const auto Setup = Match->Setup();
	const TeamId Ids[2] = {Setup.away.team, Setup.home.team};
	TSharedRef<SWrapBox> Moments = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
	Moments->AddSlot().VAlign(VAlign_Center)[Text(TEXT("하이라이트"), 12, KbuDim)];
	for (const FKbuHighlight& H : Match->Highlights())
	{
		Moments->AddSlot()[Press(H.Label, [S, H] { S->PlayClip(H.PitchSeq, H.Label); }, false, 10)];
	}
	TArray<FColumn> Innings = {{TEXT(""), 160}};
	const int32 N = FMath::Max(Box.innings, 9);
	for (int32 I = 0; I < N; ++I)
	{
		Innings.Add({FString::FromInt(I + 1), 34});
	}
	Innings.Append({{TEXT("R"), 44}, {TEXT("H"), 44}, {TEXT("E"), 44}});
	TArray<FRow> Lines;
	TSharedRef<SHorizontalBox> Bats = SNew(SHorizontalBox);
	TSharedRef<SHorizontalBox> Arms = SNew(SHorizontalBox);
	for (int32 T = 0; T < 2; ++T)
	{
		FRow R;
		R.Cells.Add(TeamName(Ids[T]));
		for (int32 I = 0; I < N; ++I)
		{
			R.Cells.Add(I < static_cast<int32>(Box.teams[T].lineScore.size()) ? FString::FromInt(Box.teams[T].lineScore[I]) : TEXT("-"));
		}
		R.Cells.Append({FString::FromInt(Box.teams[T].runs), FString::FromInt(Box.teams[T].hits), FString::FromInt(Box.teams[T].errors)});
		Lines.Add(MoveTemp(R));
		TArray<FRow> Bat;
		for (const BatterLine& B : Box.batters)
		{
			if (B.team == T && B.slot >= 0)
			{
				Bat.Add({{FString::FromInt(B.slot + 1), PlayerName(B.player), PosKo[kbu::domain::PositionIndex(B.position)], FString::FromInt(B.ab), FString::FromInt(B.r), FString::FromInt(B.h), FString::FromInt(B.hr), FString::FromInt(B.rbi), FString::FromInt(B.bb), FString::FromInt(B.so)}});
			}
		}
		Bat.StableSort([](const FRow& A, const FRow& B) { return FCString::Atoi(*A.Cells[0]) < FCString::Atoi(*B.Cells[0]); });
		TArray<FRow> Pit;
		for (const PitcherLine& P : Box.pitchers)
		{
			if (P.team == T)
			{
				const TCHAR* Mark = P.win ? TEXT(" 승") : P.loss ? TEXT(" 패") : P.save ? TEXT(" 세") : P.hold ? TEXT(" 홀") : TEXT("");
				Pit.Add({{PlayerName(P.player) + Mark, FString::Printf(TEXT("%d.%d"), P.outs / 3, P.outs % 3), FString::FromInt(P.pitches), FString::FromInt(P.h), FString::FromInt(P.r), FString::FromInt(P.er), FString::FromInt(P.bb), FString::FromInt(P.so)}});
			}
		}
		const FMargin Gap(T == 0 ? 0 : 6, 0, T == 0 ? 6 : 0, 0);
		Bats->AddSlot().FillWidth(1.0f).Padding(Gap)[Card(Table({{TEXT(""), 26}, {TEXT("타자"), 96}, {TEXT(""), 44}, {TEXT("타수"), 46}, {TEXT("득"), 34}, {TEXT("안"), 34}, {TEXT("홈"), 34}, {TEXT("타점"), 46}, {TEXT("볼"), 34}, {TEXT("삼"), 34}}, Bat), KbuPanel, FMargin(10, 8))];
		Arms->AddSlot().FillWidth(1.0f).Padding(Gap)[Card(Table({{TEXT("투수"), 130}, {TEXT("이닝"), 50}, {TEXT("투구"), 50}, {TEXT("안"), 36}, {TEXT("실"), 36}, {TEXT("자"), 36}, {TEXT("볼"), 36}, {TEXT("삼"), 36}}, Pit), KbuPanel, FMargin(10, 8))];
	}
	TSharedRef<SVerticalBox> Sheet = SNew(SVerticalBox);
	if (ResultKind == 1)
	{
		Sheet->AddSlot().FillHeight(1.0f)[Commentary()];
	}
	else
	{
		Sheet->AddSlot().FillHeight(0.62f)[Bats];
		Sheet->AddSlot().FillHeight(0.38f).Padding(0, 10, 0, 0)[Arms];
	}
	// 이 경기에서 나온 기록 (구단 운영 경기만)
	TSharedRef<SWrapBox> Feats = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(14, 4));
	if (const auto F = S->Franchise())
	{
		for (const auto& Item : F->GameNews(S->ViewingPast() ? S->PastGame : kbu::GameId(), *Match))
		{
			Feats->AddSlot()[Text(TEXT("★ ") + KbuToFString(Item.title), 12, Item.weight >= 2 ? KbuGold : KbuInk, Item.weight >= 2)];
		}
	}
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.006f, 0.010f, 0.018f, 0.94f)).Padding(FMargin(36, 22))[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 30, 0)[Text(S->ViewingPast() ? S->PastDay + TEXT(" 경기") : FString(Box.finished ? TEXT("경기 종료") : TEXT("경기 중단 (비)")), 24, KbuInk, true)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Choice(TEXT("보기"), {TEXT("기록지"), TEXT("문자 중계")}, ResultKind, [this](int32 I) { ResultKind = I; Session->Touch(); })]
			+ SHorizontalBox::Slot().AutoWidth()[Press(S->ViewingPast() ? TEXT("돌아가기") : S->Franchise() ? TEXT("구단으로 (진행 계속)") : TEXT("첫 화면으로"), [S] { S->LeaveMatch(); }, true, 14)]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)[Card(SNew(SBox).HeightOverride(82)[Table(Innings, Lines)])]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, Feats->GetChildren()->Num() > 0 ? 8 : 0)[Feats]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Moments]
		+ SVerticalBox::Slot().FillHeight(1.0f)[Sheet]];
}

// 경기 전체 문자 중계. 타석마다 그 장면을 다시 볼 수 있다
TSharedRef<SWidget> SKbuUi::Commentary()
{
	const auto Match = Session->Match();
	const auto& Log = Match->Replay().ShownEvents();
	if (const uint64 Seed = Match->Setup().seed; Seed != CommentaryGame) // 다른 경기는 처음부터 보여 준다
	{
		CommentaryGame = Seed;
		Scrolls.Remove(TEXT("commentary"));
	}
	TSharedRef<SScrollBox> List = SNew(SScrollBox).OnUserScrolled_Lambda([this](float Offset) { Scrolls.Add(TEXT("commentary"), Offset); });
	std::vector<GameEvent> Part;
	uint32 Pitch = 0;
	PlayerId Who;
	auto Flush = [&]
	{
		if (Part.empty())
		{
			return;
		}
		const bool bFirst = Part.front().type == EventType::GameStart;
		if (!bFirst)
		{
			Part.insert(Part.begin(), Log.front()); // 팀 이름은 경기 시작 이벤트에 있다
		}
		TArray<FString> Lines;
		KbuToFString(RenderTextLog(Match->Pack(), Part)).ParseIntoArrayLines(Lines);
		if (!bFirst)
		{
			Lines.RemoveAt(0, FMath::Min(2, Lines.Num())); // 넣어 준 경기 시작 두 줄
		}
		for (FString& L : Lines)
		{
			L.TrimStartAndEndInline();
		}
		const bool bPlay = Who.IsValid() && Pitch > 0;
		if (!Lines.IsEmpty())
		{
			const bool bHead = Lines[0].StartsWith(TEXT("---"));
			if (bHead)
			{
				List->AddSlot().Padding(0, 12, 0, 4)[Text(Lines[0].Replace(TEXT("---"), TEXT("")).TrimStartAndEnd(), 14, KbuGold, true)];
				Lines.RemoveAt(0);
			}
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(64)[bPlay ? Press(TEXT("장면"), [S = Session, Pitch, Label = PlayerName(Who)] { S->PlayClip(Pitch, Label); }, false, 10) : StaticCastSharedRef<SWidget>(SNew(SBox))]];
			Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(FString::Join(Lines, TEXT("\n")))).Font(Font(12)).ColorAndOpacity(bPlay ? KbuInk : KbuDim).AutoWrapText(true)];
			if (!Lines.IsEmpty())
			{
				List->AddSlot().Padding(0, 2)[Row];
			}
		}
		Part.clear();
		Pitch = 0;
		Who = PlayerId();
	};
	for (const GameEvent& E : Log)
	{
		if (E.type == EventType::InningStart)
		{
			Flush();
		}
		Part.push_back(E);
		Pitch = E.type == EventType::PitchThrown ? E.seq : Pitch;
		if (E.type == EventType::PlateAppearanceEnd)
		{
			Who = std::get<PlateAppearanceEndData>(E.data).batter;
			Flush();
		}
	}
	Flush();
	if (const float* Kept = Scrolls.Find(TEXT("commentary")))
	{
		List->SetScrollOffset(*Kept);
	}
	return Card(List);
}

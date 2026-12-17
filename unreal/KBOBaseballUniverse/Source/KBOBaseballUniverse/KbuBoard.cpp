#include "KbuBoard.h"

#include "KbuSession.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Lit(1.0f, 0.93f, 0.75f);
const FLinearColor Gold(1.0f, 0.62f, 0.10f);

TSharedRef<SWidget> Cell(TFunction<FString()> Text, float Width, int32 Size, const FLinearColor& Color = Lit)
{
	return SNew(SBox).WidthOverride(Width).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(STextBlock)
		.Text_Lambda([Text = MoveTemp(Text)] { return FText::FromString(Text()); })
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", Size)).ColorAndOpacity(Color)];
}

// 이닝별 득점. 0~11 = 1~12회, 12 = 합계, 13 = 안타. 아직 치르지 않은 회는 빈칸
FString Score(const UKbuSession* Session, int32 Team, int32 Column)
{
	using namespace kbu::match;
	const FKbuReplay* Stage = Session->Stage();
	if (!Stage)
	{
		return FString();
	}
	const FKbuBoard& Now = Stage->Board();
	if (Column == 12)
	{
		return FString::FromInt(Now.Score[Team]);
	}
	int32 Runs = 0;
	int32 Hits = 0;
	for (const GameEvent& E : Stage->ShownEvents())
	{
		if ((E.snap.half == Half::Top ? 0 : 1) != Team)
		{
			continue;
		}
		Runs += E.type == EventType::Run && E.snap.inning == Column + 1 ? 1 : 0;
		Hits += E.type == EventType::PlateAppearanceEnd && IsHit(std::get<PlateAppearanceEndData>(E.data).result) ? 1 : 0;
	}
	if (Column == 13)
	{
		return FString::FromInt(Hits);
	}
	const bool bReached = Now.Inning > Column + 1 || (Now.Inning == Column + 1 && (Team == 0 || !Now.bTop));
	return bReached ? FString::FromInt(Runs) : FString();
}

// 지금 타순의 선수. 교체가 있었으면 들어온 선수
kbu::PlayerId InOrder(const UKbuSession* Session, int32 Team, int32 Slot)
{
	using namespace kbu::match;
	kbu::PlayerId Out;
	if (const FKbuReplay* Stage = Session->Stage())
	{
		for (const GameEvent& E : Stage->ShownEvents())
		{
			if (const auto* L = std::get_if<LineupData>(&E.data); L && L->team == Team)
			{
				Out = L->order[Slot];
			}
			else if (const auto* Sub = std::get_if<SubstitutionData>(&E.data); Sub && Sub->team == Team && Sub->battingSlot == Slot)
			{
				Out = Sub->in;
			}
		}
	}
	return Out;
}
} // namespace

TSharedRef<SWidget> MakeKbuBoard(UKbuSession* Session, bool bLineups, bool bCard)
{
	auto Name = [Session](int32 Team)
	{
		const auto Match = Session->Match();
		if (!Match)
		{
			return FString();
		}
		const auto Setup = Match->Setup();
		return KbuToFString(Match->Pack().GetTeam(Team == 0 ? Setup.away.team : Setup.home.team).shortName);
	};
	auto Person = [Session](kbu::PlayerId Id) { return Session->Match() && Id.IsValid() ? KbuToFString(Session->Match()->Pack().GetPlayer(Id).nameKo) : FString(); };
	auto Board = [Session] { return Session->Stage() ? Session->Stage()->Board() : FKbuBoard(); };
	auto Row = [&](TFunction<FString()> Head, TFunction<FString(int32)> Body, const FLinearColor& Color)
	{
		TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		Out->AddSlot().AutoWidth()[Cell(MoveTemp(Head), 230.0f, 44, Color)];
		for (int32 I = 0; I < 14; ++I)
		{
			Out->AddSlot().AutoWidth()[Cell([Body, I] { return Body(I); }, I < 12 ? 78.0f : 125.0f, I < 12 ? 40 : 48, I < 12 ? Color : Gold)];
		}
		return Out;
	};
	auto Dots = [Board](const TCHAR* Label, int32 FKbuBoard::* Count, int32 Max)
	{
		return [Board, Label, Count, Max]
		{
			FString Out(Label);
			for (int32 I = 0; I < Max; ++I)
			{
				Out += Board().*Count > I ? TEXT(" ●") : TEXT(" ○");
			}
			return Out;
		};
	};
	auto Lines = [&]
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Row([] { return FString(); }, [](int32 I) { return I < 12 ? FString::FromInt(I + 1) : FString(I == 12 ? TEXT("R") : TEXT("H")); }, FLinearColor(0.55f, 0.58f, 0.62f))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Row([Name] { return Name(0); }, [Session](int32 I) { return Score(Session, 0, I); }, Lit)]
			+ SVerticalBox::Slot().AutoHeight()[Row([Name] { return Name(1); }, [Session](int32 I) { return Score(Session, 1, I); }, Lit)];
	};
	const TSharedRef<SWidget> Middle = bCard ? SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.020f, 0.021f, 0.024f)).Padding(FMargin(20, 14))[SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cell([Board, Name] { return Name(Board().bTop ? 0 : 1) + TEXT("  타자"); }, 720.0f, 34, FLinearColor(1.0f, 0.22f, 0.20f))]
				+ SVerticalBox::Slot().AutoHeight()[Cell([Board, Person] { return Person(Board().Batter); }, 720.0f, 100, FLinearColor::White)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Cell([Board, Person] { return TEXT("투수 ") + Person(Board().Pitcher); }, 520.0f, 40)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)[Cell(Dots(TEXT("B"), &FKbuBoard::Balls, 3), 520.0f, 38, FLinearColor(0.3f, 1.0f, 0.4f))]
				+ SVerticalBox::Slot().AutoHeight()[Cell(Dots(TEXT("S"), &FKbuBoard::Strikes, 2), 520.0f, 38, Gold)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)[Cell(Dots(TEXT("O"), &FKbuBoard::Outs, 2), 520.0f, 38, FLinearColor(1.0f, 0.25f, 0.2f))]]]
		+ SVerticalBox::Slot().AutoHeight()[Lines()]]
		: SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.004f, 0.006f, 0.010f)).Padding(FMargin(20, 24))[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Row([] { return FString(); }, [](int32 I) { return I < 12 ? FString::FromInt(I + 1) : FString(I == 12 ? TEXT("R") : TEXT("H")); }, FLinearColor(0.45f, 0.55f, 0.65f))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14)[Row([Name] { return Name(0); }, [Session](int32 I) { return Score(Session, 0, I); }, Lit)]
		+ SVerticalBox::Slot().AutoHeight()[Row([Name] { return Name(1); }, [Session](int32 I) { return Score(Session, 1, I); }, Lit)]
		+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Cell(Dots(TEXT("B"), &FKbuBoard::Balls, 3), 270.0f, 40, FLinearColor(0.3f, 1.0f, 0.4f))]
			+ SHorizontalBox::Slot().AutoWidth()[Cell(Dots(TEXT("S"), &FKbuBoard::Strikes, 2), 210.0f, 40, Gold)]
			+ SHorizontalBox::Slot().AutoWidth()[Cell(Dots(TEXT("O"), &FKbuBoard::Outs, 2), 210.0f, 40, FLinearColor(1.0f, 0.25f, 0.2f))]
			+ SHorizontalBox::Slot().AutoWidth()[Cell([Board, Person] { return TEXT("투수 ") + Person(Board().Pitcher); }, 370.0f, 38)]
			+ SHorizontalBox::Slot().AutoWidth()[Cell([Board, Person] { return TEXT("타자 ") + Person(Board().Batter); }, 370.0f, 38)]]];
	if (!bLineups)
	{
		return Middle;
	}
	auto Order = [&](int32 Team, const FLinearColor& Back)
	{
		TSharedRef<SVerticalBox> Out = SNew(SVerticalBox);
		Out->AddSlot().AutoHeight().Padding(0, 4, 0, 6)[Cell([Name, Team] { return Name(Team); }, 215.0f, 34, Gold)];
		for (int32 I = 0; I < 9; ++I)
		{
			Out->AddSlot().FillHeight(1.0f).VAlign(VAlign_Center)[Cell([Session, Person, Team, I] { return FString::Printf(TEXT("%d %s"), I + 1, *Person(InOrder(Session, Team, I))); }, 215.0f, 30)];
		}
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Back).Padding(0)[Out];
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Order(0, bCard ? FLinearColor(0.016f, 0.018f, 0.024f) : FLinearColor(0.006f, 0.016f, 0.040f))]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Middle]
		+ SHorizontalBox::Slot().AutoWidth()[Order(1, bCard ? FLinearColor(0.060f, 0.012f, 0.016f) : FLinearColor(0.040f, 0.008f, 0.012f))];
}

TSharedRef<SWidget> MakeKbuTallBoard(UKbuSession* Session)
{
	auto Board = [Session] { return Session->Stage() ? Session->Stage()->Board() : FKbuBoard(); };
	auto Person = [Session](kbu::PlayerId Id) { return Session->Match() && Id.IsValid() ? KbuToFString(Session->Match()->Pack().GetPlayer(Id).nameKo) : FString(); };
	auto Name = [Session](int32 Team, bool bFull)
	{
		const auto Match = Session->Match();
		if (!Match)
		{
			return FString();
		}
		const auto Setup = Match->Game().CurrentSetup();
		const auto& T = Match->Pack().GetTeam(Team == 0 ? Setup.away.team : Setup.home.team);
		return KbuToFString(bFull ? T.nameKo : T.shortName);
	};
	auto Panel = [](const FLinearColor& Back, const FMargin& Pad, const TSharedRef<SWidget>& Inside) -> TSharedRef<SWidget>
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Back).Padding(Pad)[Inside];
	};
	const FLinearColor White(0.92f, 0.94f, 1.0f);
	const FLinearColor Lime(0.65f, 0.95f, 0.15f);
	auto Order = [&](int32 Team) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Out = SNew(SVerticalBox);
		Out->AddSlot().AutoHeight()[Panel(Team == 1 ? FLinearColor(0.010f, 0.060f, 0.260f) : FLinearColor(0.050f, 0.016f, 0.010f), FMargin(0, 26), Cell([Name, Team] { return Name(Team, false); }, 390.0f, 60, White))];
		Out->AddSlot().AutoHeight().Padding(0, 8)[Cell([Team] { return FString(Team == 1 ? TEXT("HOME") : TEXT("AWAY")); }, 390.0f, 26, Gold)];
		for (int32 I = 0; I < 9; ++I)
		{
			Out->AddSlot().FillHeight(1.0f).VAlign(VAlign_Center)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Cell([I] { return FString::FromInt(I + 1); }, 90.0f, 40, Lime)]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(290.0f).VAlign(VAlign_Center)[SNew(STextBlock)
					.Text_Lambda([Session, Person, Team, I] { return FText::FromString(Person(InOrder(Session, Team, I))); })
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 42)).ColorAndOpacity(White)]]];
		}
		return Panel(FLinearColor(0.022f, 0.009f, 0.006f), FMargin(0), Out);
	};
	auto Row = [&](TFunction<FString()> Head, TFunction<FString(int32)> Body, const FLinearColor& Color)
	{
		TSharedRef<SHorizontalBox> Out = SNew(SHorizontalBox);
		Out->AddSlot().AutoWidth()[Cell(MoveTemp(Head), 390.0f, 44, Color)];
		for (int32 I = 0; I < 14; ++I)
		{
			Out->AddSlot().AutoWidth()[Cell([Body, I] { return Body(I); }, I < 12 ? 94.0f : 160.0f, 46, I < 12 ? Color : Gold)];
		}
		return Out;
	};
	auto Dots = [Board](const TCHAR* Label, int32 FKbuBoard::* Count, int32 Max)
	{
		return [Board, Label, Count, Max]
		{
			FString Out(Label);
			for (int32 I = 0; I < Max; ++I)
			{
				Out += Board().*Count > I ? TEXT(" ●") : TEXT(" ○");
			}
			return Out;
		};
	};
	const TSharedRef<SWidget> Video = Panel(FLinearColor(0.006f, 0.060f, 0.330f), FMargin(0), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Panel(FLinearColor(0.010f, 0.014f, 0.024f), FMargin(0, 22), SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell([] { return FString(TEXT("타자")); }, 200.0f, 34, Gold)]
			+ SHorizontalBox::Slot().FillWidth(2.2f)[Cell([Board, Person] { return Person(Board().Batter); }, 560.0f, 62, White)])]
		+ SVerticalBox::Slot().FillHeight(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Center)[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Cell([Name] { return Name(0, false) + TEXT("  vs  ") + Name(1, false); }, 1000.0f, 48, FLinearColor(0.55f, 0.75f, 1.0f))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 18)[Cell([Board, Person] { return Person(Board().Pitcher); }, 1000.0f, 120, White)]
			+ SVerticalBox::Slot().AutoHeight()[Cell([] { return FString(TEXT("투수")); }, 1000.0f, 40, Gold)]]
		+ SVerticalBox::Slot().AutoHeight()[Panel(FLinearColor(0.004f, 0.020f, 0.090f), FMargin(0, 14), SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.2f)[Cell(Dots(TEXT("B"), &FKbuBoard::Balls, 3), 380.0f, 44, FLinearColor(0.3f, 1.0f, 0.4f))]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(Dots(TEXT("S"), &FKbuBoard::Strikes, 2), 320.0f, 44, Gold)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Cell(Dots(TEXT("O"), &FKbuBoard::Outs, 2), 320.0f, 44, FLinearColor(1.0f, 0.25f, 0.2f))])]);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Order(1)]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Video]
			+ SHorizontalBox::Slot().AutoWidth()[Order(0)]]
		+ SVerticalBox::Slot().AutoHeight()[Panel(FLinearColor(0.006f, 0.008f, 0.014f), FMargin(0, 10), SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Row([] { return FString(); }, [](int32 I) { return I < 12 ? FString::FromInt(I + 1) : FString(I == 12 ? TEXT("R") : TEXT("H")); }, FLinearColor(0.45f, 0.55f, 0.65f))]
			+ SVerticalBox::Slot().AutoHeight()[Row([Name] { return Name(0, false); }, [Session](int32 I) { return Score(Session, 0, I); }, White)]
			+ SVerticalBox::Slot().AutoHeight()[Row([Name] { return Name(1, false); }, [Session](int32 I) { return Score(Session, 1, I); }, White)])];
}

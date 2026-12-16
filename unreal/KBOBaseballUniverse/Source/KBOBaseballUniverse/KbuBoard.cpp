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

TSharedRef<SWidget> MakeKbuBoard(UKbuSession* Session, bool bLineups)
{
	auto Name = [Session](int32 Team)
	{
		const auto Match = Session->Match();
		if (!Match)
		{
			return FString();
		}
		const auto Setup = Match->Game().CurrentSetup();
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
	const TSharedRef<SWidget> Middle = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.004f, 0.006f, 0.010f)).Padding(FMargin(20, 24))[SNew(SVerticalBox)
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
		+ SHorizontalBox::Slot().AutoWidth()[Order(0, FLinearColor(0.006f, 0.016f, 0.040f))]
		+ SHorizontalBox::Slot().FillWidth(1.0f)[Middle]
		+ SHorizontalBox::Slot().AutoWidth()[Order(1, FLinearColor(0.040f, 0.008f, 0.012f))];
}

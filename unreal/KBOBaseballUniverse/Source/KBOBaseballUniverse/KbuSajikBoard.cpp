#include "KbuBoard.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "KbuLineupData.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

// 사직야구장 전광판 [2026년 야간경기 사진의 화면을 재서 옮겼다]: 양옆 두 팀 타순, 가운데 지금 타자, 투구 띠, 점수판
namespace KbuSajik
{
using namespace KbuLineup;

constexpr float Width = 1920, Height = 900;
constexpr float X0 = 14, X1 = 434, X2 = 1486, X3 = 1906;          // 왼쪽 타순 | 가운데 | 오른쪽 타순
constexpr float Y0 = 8, Y1 = 88, Y2 = 661, Y3 = 753, Y4 = 892;    // 구단 이름 | 타순 | 투구 띠 | 점수
constexpr uint32 Ink = 0xF4F2FF, Teal = 0x6FE3C4, Gold = 0xF0E68C, Rule = 0x77769A, Amber = 0xF0A23C;

FLinearColor Tone(uint32 C, float A = 1)
{
	FLinearColor Out(FColor(C >> 16, (C >> 8) & 255, C & 255));
	Out.A = A;
	return Out;
}

enum class ESide : uint8 { Left, Center, Right };

struct FItem
{
	FVector2f At, Size;
	FLinearColor Tint;
	const FSlateBrush* Brush = nullptr;
	FString Label;
	FSlateFontInfo Font;
	float ScaleX = 1;
	float Lean = 0; // 오른쪽으로 기울인 정도
};

struct FScreen
{
	TArray<FItem> Items;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	FSlateRoundedBoxBrush Now{Tone(0x0A0E2A, 0.85f), 14.0f, Tone(0xE6E06A), 3.0f};       // 지금 타자와 투수: 노란 테두리
	FSlateRoundedBoxBrush Next{FLinearColor::Transparent, 14.0f, Tone(0xE8E8FF), 3.0f};    // 수비 팀의 다음 타자: 흰 테두리
	FSlateRoundedBoxBrush Edge{FLinearColor::Transparent, 12.0f, Tone(0xC9C8D8), 4.0f};    // 기록 칸
	FSlateRoundedBoxBrush Dot{FLinearColor::White, 16.0f};
	FTally T;
	FKbuBoard B;
	const kbu::data::LoadedPack* Pack = nullptr;
	FString Club[2], Word[2];
	const FSlateBrush* Mark[2] = {};
	TArray<FString> Ump;

	void Box(float X, float Y, float W, float H, const FLinearColor& Tint, const FSlateBrush* Brush = nullptr)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.At = FVector2f(X, Y);
		I.Size = FVector2f(W, H);
		I.Tint = Tint;
		I.Brush = Brush ? Brush : White;
	}

	void Shade(float X, float Y, float W, float H, uint32 Top, uint32 Bottom, int32 N = 24) // 위에서 아래로 바뀌는 색
	{
		const FLinearColor A = Tone(Top), Z = Tone(Bottom);
		for (int32 I = 0; I < N; ++I)
		{
			const float P = FMath::RoundToFloat(H * I / N), Q = FMath::RoundToFloat(H * (I + 1) / N);
			Box(X, Y + P, W, Q - P, FMath::Lerp(A, Z, float(I) / (N - 1)));
		}
	}

	void Frame(float X, float Y, float W, float H, uint32 Color = Rule, float D = 3)
	{
		const FLinearColor C = Tone(Color);
		Box(X, Y, W, D, C);
		Box(X, Y + H - D, W, D, C);
		Box(X, Y, D, H, C);
		Box(X + W - D, Y, D, H, C);
	}

	// Y 는 글자 가운데. 너비 Most 를 넘으면 가로로 좁힌다. Squeeze: 그 밖에 늘 좁히는 정도
	void Text(float X, float Y, const FString& S, int32 Pt, uint32 Color = Ink, ESide Side = ESide::Center, float Most = 1000, float Squeeze = 1, int32 Stroke = 0, float Skew = 0, float Alpha = 1)
	{
		if (S.IsEmpty())
		{
			return;
		}
		FItem& I = Items.AddDefaulted_GetRef();
		I.Tint = Tone(Color, Alpha);
		I.Label = S;
		I.Font = Hangul(Pt);
		I.Font.OutlineSettings.OutlineSize = Stroke;
		I.Font.OutlineSettings.OutlineColor = I.Tint;
		I.Lean = Skew;
		I.Size = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, I.Font));
		I.ScaleX = FMath::Min(Squeeze, Most / FMath::Max(1.0f, I.Size.X));
		const float W = I.Size.X * I.ScaleX;
		I.At = FVector2f(Side == ESide::Left ? X : Side == ESide::Right ? X - W : X - W / 2, Y - I.Size.Y / 2);
	}

	void Fit(float X, float Y, float W, float H, const FSlateBrush* Brush, float Opacity = 1)
	{
		if (!Brush || Brush->DrawAs == ESlateBrushDrawType::NoDrawType || Brush->ImageSize.X <= 0)
		{
			return;
		}
		const float K = FMath::Min(W / Brush->ImageSize.X, H / Brush->ImageSize.Y);
		const float A = Brush->ImageSize.X * K, C = Brush->ImageSize.Y * K;
		Box(X + (W - A) / 2, Y + (H - C) / 2, A, C, FLinearColor(1, 1, 1, Opacity), Brush);
	}

	static bool Real(const FSlateBrush* Brush) { return Brush && Brush->DrawAs != ESlateBrushDrawType::NoDrawType; }

	FString Name(PlayerId Id) const { return Id.IsValid() && Id.value < Pack->players.size() ? KbuToFString(Pack->GetPlayer(Id).nameKo) : FString(); }

	void Lineup(UKbuSession* Session, int32 Team)
	{
		const float X = Team == 0 ? X0 : X2, W = X1 - X0;
		Shade(X, Y0, W, Y1 - Y0, 0x080B26, 0x101A48, 10);
		Shade(X, Y1, W, Y2 - Y1, 0x080C2C, 0x164090, 32);
		Fit(X + 26, Y1 + 100, W - 52, 380, Mark[Team], 0.07f); // 바탕에 비치는 구단 마크
		Frame(X, Y0, W, Y1 - Y0 + 3);
		Frame(X, Y1, W, Y2 - Y1 + 3);
		Fit(X + 1, Y0 - 25, 130, 130, Mark[Team]);
		Text(X + 272, Y0 + 25, Word[Team], 29, Ink, ESide::Center, 292);
		Text(X + 384, Y0 + 60, TEXT("AVG"), 22, Ink, ESide::Right);
		for (int32 I = 0; I <= 9; ++I)
		{
			const bool bArm = I == 9;
			const PlayerId Id = bArm ? T.Arm[Team] : T.Order[Team][I];
			if (!Id.IsValid())
			{
				continue;
			}
			const float Y = 125 + 54.3f * I;
			const bool bBatting = B.BattingTeam() == Team;
			if (bArm ? !bBatting : bBatting && Id == B.Batter)
			{
				Box(X + 7, Y - 27, W - 14, 54, FLinearColor::White, &Now);
			}
			else if (!bArm && !bBatting && T.Next[Team] == I)
			{
				Box(X + 7, Y - 27, W - 14, 54, FLinearColor::White, &Next);
			}
			if (!bArm)
			{
				Text(X + 46, Y, FString::FromInt(I + 1), 28);
			}
			const FString Who = Name(Id);
			const int32 N = Who.Len();
			if (N == 2 || N == 3) // 짧은 이름은 네 글자 너비로 벌린다
			{
				for (int32 K = 0; K < N; ++K)
				{
					Text(X + 99 + 102.0f * K / (N - 1), Y, Who.Mid(K, 1), 30);
				}
			}
			else
			{
				Text(X + 150, Y, Who, 30, Ink, ESide::Center, 140);
			}
			Text(X + 264, Y, PositionKey(bArm ? Position::Pitcher : T.Spot[Team][I]), 26, Teal, ESide::Center, 60);
			const auto L = Season(Session, Id, bArm);
			const FString Value = bArm ? (L.pit.outs > 0 ? FString::Printf(TEXT("%.2f"), L.pit.Era()) : FString(TEXT("-"))) : L.bat.pa > 0 ? Rate(L.bat.Avg()) : FString(TEXT("-"));
			Text(X + 386, Y, Value, 28, Ink, ESide::Right, 80);
		}
	}

	void Card(UKbuSession* Session)
	{
		Shade(X1, Y0, X2 - X1, Y2 - Y0, 0x0B0F3C, 0x151C66, 20);
		constexpr float L = 466, R = 1451, U = 26, D = 631;
		const FSlateBrush* Own = Art(TEXT("sajik_g.png")); // 마크가 든 배경은 이 컴퓨터에만 있다
		const FSlateBrush* Back = Real(Own) ? Own : Art(TEXT("sajik_bare.jpg"));
		Box(L, U, R - L, D - U, FLinearColor::White, Back);
		Frame(L, U, R - L, D - U, 0x5E6296, 3);
		Frame(X1, Y0, X2 - X1, Y2 - Y0 + 3);
		Fit(1270, 54, 146, 42, Art(TEXT("sajik_giants.png")));

		const PlayerId Id = B.Batter;
		if (!Id.IsValid())
		{
			return;
		}
		const int32 Team = B.BattingTeam();
		int32 Slot = INDEX_NONE;
		for (int32 I = 0; I < 9; ++I)
		{
			Slot = T.Order[Team][I] == Id ? I : Slot;
		}
		const int32 No = BackNumber(Pack->GetPlayer(Id).sourceId);
		Text(522, 420, No >= 0 ? FString::FromInt(No) : FString(), 66, 0xF4304A, ESide::Left, 200, 0.92f, 2, 0.24f);
		Text(520, 502, Name(Id), 64, 0xFFFFFF, ESide::Left, 300, 0.90f, 2);
		if (Slot != INDEX_NONE)
		{
			Text(524, 574, PositionWord(T.Spot[Team][Slot]), 21, Ink, ESide::Left, 300, 1.0f, 1, 0.24f);
		}

		auto Stat = [this, R](const TCHAR* Title, float Tab, float Top, float Bottom)
		{
			constexpr float Left = 860, Cell = 14;
			Box(Left, Top, R - Left, Bottom - Top, Tone(0x33364A, 0.97f));
			for (int32 Row = 0; Top + Cell * Row < Bottom; ++Row)
			{
				for (int32 Column = Row % 2; Left + Cell * Column < R; Column += 2)
				{
					const float X = Left + Cell * Column, Y = Top + Cell * Row;
					Box(X, Y, FMath::Min(Cell, R - X), FMath::Min(Cell, Bottom - Y), Tone(0x50546C, 0.94f));
				}
			}
			Box(Left - 2, Top - 2, R - Left + 4, Bottom - Top + 4, FLinearColor::White, &Edge);
			Box(Left - 4, Tab, 284, 36, Tone(0xD5D4DE));
			Box(Left + 10, Tab + 4, 256, 28, Tone(0x3C2624));
			Text(Left + 138, Tab + 18, Title, 19);
		};
		Stat(TEXT("오 늘 의 기 록"), 254, 280, 384);
		Stat(TEXT("시 즌 기 록"), 398, 424, 629);
		const TArray<FString>* Done = T.Today.Find(Id.value);
		if (Done && Done->Num() > 0)
		{
			const int32 From = FMath::Max(0, Done->Num() - 6);
			for (int32 I = From; I < Done->Num(); ++I)
			{
				Text(926 + 93.0f * (I - From), 338, (*Done)[I], 25, Ink, ESide::Center, 84);
			}
		}
		const auto H = Season(Session, Id, false).bat;
		const bool bAny = H.pa > 0;
		const TPair<const TCHAR*, FString> Cells[] = {{TEXT("타수"), FString::FromInt(H.ab)}, {TEXT("타율"), bAny ? Rate(H.Avg()) : FString(TEXT("-"))}, {TEXT("타점"), FString::FromInt(H.rbi)}, {TEXT("홈런"), FString::FromInt(H.hr)},
			{TEXT("안타"), FString::FromInt(H.h)}, {TEXT("도루"), FString::FromInt(H.sb)}, {TEXT("출루율"), bAny ? Rate(H.Obp()) : FString(TEXT("-"))}, {TEXT("장타율"), bAny ? Rate(H.Slg()) : FString(TEXT("-"))}};
		for (int32 I = 0; I < 8; ++I)
		{
			const float X = 948 + 140.0f * (I % 4), Y = I < 4 ? 456 : 546;
			Text(X, Y, Cells[I].Key, 23, Amber);
			Text(X, Y + 45, Cells[I].Value, 29);
		}
	}

	void Band()
	{
		for (int32 Team = 0; Team < 2; ++Team)
		{
			const float X = Team == 0 ? X0 : X2, W = X1 - X0;
			Shade(X, Y2, W, Y3 - Y2, 0x101A4C, 0x16357E, 10);
			Frame(X, Y2, W, Y3 - Y2 + 3);
			const TCHAR* Keys[] = {TEXT("T"), TEXT("B"), TEXT("S"), TEXT("K")};
			const int32 V[] = {T.T[Team], T.Balls[Team], T.Strikes[Team], T.K[Team]};
			const float At[] = {0.055f, 0.335f, 0.565f, 0.79f}, Of[] = {0.18f, 0.445f, 0.675f, 0.895f};
			for (int32 I = 0; I < 4; ++I)
			{
				Text(X + W * At[I], 707, Keys[I], 38, Ink, ESide::Center, 100, 0.62f);
				Text(X + W * Of[I], 707, FString::FromInt(V[I]), 34, Gold, ESide::Center, 58);
			}
		}
		Shade(X1, Y2, X2 - X1, Y3 - Y2, 0x101A4C, 0x16357E, 10);
		Frame(X1, Y2, X2 - X1, Y3 - Y2 + 3);
		if (Ump.Num() == 4)
		{
			const TCHAR* Keys[] = {TEXT("CH"), TEXT("Ⅰ"), TEXT("Ⅱ"), TEXT("Ⅲ")};
			const float At[] = {38, 202, 356, 512}, Of[] = {123, 270, 430, 592};
			for (int32 I = 0; I < 4; ++I)
			{
				Text(X1 + At[I], 707, Keys[I], 34, Ink, ESide::Center, 46, 0.70f);
				Text(X1 + Of[I], 709, Ump[I], 28, Ink, ESide::Center, 92);
			}
		}
		Text(X1 + 752, 707, TEXT("경기시간"), 34, Ink, ESide::Center, 136);
		const int32 Minutes = T.Pitches * 34 / 60; // 실제 경기처럼 공 300개에 2시간 50분쯤
		Text(X1 + 935, 706, FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60), 44, Ink, ESide::Center, 146);
	}

	void Panel(float A, float Z)
	{
		Shade(A, Y3, Z - A, Y4 - Y3, 0x24263A, 0x4A4B64, 12);
	}

	void Score()
	{
		const float Row[] = {790, 858};
		Panel(X0, 952);
		for (int32 I = 0; I < 12; ++I) // 바탕에 크게 비치는 회 번호
		{
			Text(191 + 59.8f * I, 822, FString::FromInt(I + 1), 80, 0x15162A, ESide::Center, 50, 0.72f, 2, 0, 0.35f);
		}
		Frame(X0, Y3, 952 - X0, Y4 - Y3);
		for (int32 Team = 0; Team < 2; ++Team)
		{
			Text(78, Row[Team], Club[Team], 33, Ink, ESide::Center, 112);
			for (int32 I = 0; I < 12; ++I)
			{
				if (Reached(B, Team, I + 1))
				{
					Text(191 + 59.8f * I, Row[Team], FString::FromInt(I == 11 ? T.LastColumn[Team] : T.Runs[Team].IsValidIndex(I) ? T.Runs[Team][I] : 0), 34, Ink, ESide::Center, 54);
				}
			}
			Text(918, Row[Team], FString::FromInt(T.R[Team]), 36, Ink, ESide::Center, 58);
		}

		Panel(958, 1136);
		Frame(958, Y3, 178, Y4 - Y3);
		const TCHAR* Heads[] = {TEXT("H"), TEXT("E"), TEXT("B")};
		for (int32 K = 0; K < 3; ++K)
		{
			const float X = 988 + 59.0f * K;
			Text(X, 772, Heads[K], 21, Ink, ESide::Center, 60, 0.8f);
			for (int32 Team = 0; Team < 2; ++Team)
			{
				Text(X, Team == 0 ? 813 : 863, FString::FromInt(K == 0 ? T.H[Team] : K == 1 ? T.E[Team] : T.B[Team]), 30, Ink, ESide::Center, 54);
			}
		}

		Panel(1144, 1403);
		Frame(1144, Y3, 259, Y4 - Y3);
		const TCHAR* Keys[] = {TEXT("B"), TEXT("S"), TEXT("O")};
		const TCHAR* Calls[] = {TEXT("H"), TEXT("E"), TEXT("FC")};
		const int32 Lit[] = {B.Balls, B.Strikes, B.Outs};
		const uint32 Color[] = {0x58E06A, 0xF0C860, 0xF05048};
		for (int32 K = 0; K < 3; ++K)
		{
			const float Y = 777 + 45.0f * K;
			Text(1164, Y, Keys[K], 28, Ink, ESide::Center, 60, 0.72f);
			for (int32 I = 0; I < FMath::Min(Lit[K], K == 0 ? 3 : 2); ++I)
			{
				Box(1208 + 40.0f * I, Y - 16, 32, 32, Tone(Color[K]), &Dot);
			}
			Text(1332, Y, Calls[K], 28, T.Decision == K ? Gold : Ink, ESide::Center, 60, 0.72f);
		}

		const FSlateBrush* Bank = Art(TEXT("sajik_bnk.png")); // 실제 광고 칸. 이 컴퓨터에만 있다
		Box(1412, Y3, 228, Y4 - Y3, Tone(0xF2EEF6));
		if (Real(Bank))
		{
			Box(1412, Y3, 228, Y4 - Y3, FLinearColor::White, Bank);
		}
		else
		{
			Text(1526, 822, TEXT("BUSAN"), 34, 0x2A2C40, ESide::Center, 200);
		}

		Panel(1650, X3);
		Frame(1650, Y3, X3 - 1650, 70);
		Frame(1650, 822, X3 - 1650, Y4 - 822);
		if (T.Kmh > 0.0)
		{
			Text(1806, 788, FString::FromInt(FMath::RoundToInt(T.Kmh)), 38, Ink, ESide::Right, 130);
		}
		Text(X3 - 8, 778, TEXT("km/h"), 25, Ink, ESide::Right, 90, 0.66f);
	}

	void Update(UKbuSession* Session)
	{
		const auto* Stage = Session->Stage();
		const auto Match = Session->Match();
		if (!Stage || !Match)
		{
			Items.Reset();
			return;
		}
		const FKbuBoard Live = Stage->Board();
		const bool Fresh = Items.IsEmpty() || Pack != &Match->Pack() || T.Key != Stage;
		if (!Fresh && T.Seen == Stage->ShownEvents().size() && B.Batter == Live.Batter && B.Pitcher == Live.Pitcher && B.Inning == Live.Inning && B.bTop == Live.bTop
			&& B.Balls == Live.Balls && B.Strikes == Live.Strikes && B.Outs == Live.Outs)
		{
			return;
		}
		if (Fresh)
		{
			T = FTally();
			Pack = &Match->Pack();
			const auto Setup = Match->Setup();
			const kbu::TeamId Teams[] = {Setup.away.team, Setup.home.team};
			for (int32 I = 0; I < 2; ++I)
			{
				if (Teams[I].IsValid() && Teams[I].value < Pack->teams.size())
				{
					Club[I] = KbuToFString(Pack->GetTeam(Teams[I]).shortName);
					Word[I] = English(*Pack, Teams[I]);
					Mark[I] = Logo(*Pack, Teams[I]);
				}
			}
			Ump = Crew(GetTypeHash(Match.Get()));
		}
		T.Update(Session);
		B = Live;
		Items.Reset();
		Box(0, 0, Width, Height, Tone(0x05060C));
		Card(Session);
		Lineup(Session, 0);
		Lineup(Session, 1);
		Band();
		Score();
	}

	// 재질이 다른 그림은 층을 올려야 그린 순서가 지켜진다
	int32 Paint(const FGeometry& Geo, FSlateWindowElementList& Out, int32 Layer) const
	{
		const FSlateBrush* Last = nullptr;
		bool bText = false;
		for (const FItem& I : Items)
		{
			if (I.Brush != Last || bText != (I.Brush == nullptr))
			{
				++Layer;
			}
			Last = I.Brush;
			bText = I.Brush == nullptr;
			const auto G = Geo.ToPaintGeometry(I.Size, FSlateLayoutTransform(I.At), FSlateRenderTransform(FMatrix2x2(I.ScaleX, 0.0f, -I.Lean, 1.0f), FVector2D(I.Lean * I.Size.Y / 2, 0.0f)), FVector2f::ZeroVector);
			if (I.Brush)
			{
				FSlateDrawElement::MakeBox(Out, Layer, G, I.Brush, ESlateDrawEffect::None, I.Tint * I.Brush->GetTint(FWidgetStyle()));
			}
			else
			{
				FSlateDrawElement::MakeText(Out, Layer, G, I.Label, I.Font, ESlateDrawEffect::None, I.Tint);
			}
		}
		return Layer + 1;
	}
};

class SSajikBoard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSajikBoard) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, UKbuSession* InSession)
	{
		Session = InSession;
		SetCanTick(false);
		ForceVolatile(true);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Width, Height); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (UKbuSession* Live = Session.Get())
		{
			Screen.Update(Live);
			return Screen.Paint(Geo, Out, Layer);
		}
		return Layer + 1;
	}

private:
	TWeakObjectPtr<UKbuSession> Session;
	mutable FScreen Screen;
};
} // namespace KbuSajik

TSharedRef<SWidget> MakeKbuSajikBoard(UKbuSession* Session)
{
	return SNew(KbuSajik::SSajikBoard, Session);
}

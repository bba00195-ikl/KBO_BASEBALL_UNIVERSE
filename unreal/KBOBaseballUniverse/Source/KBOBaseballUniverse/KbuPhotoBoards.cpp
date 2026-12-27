#include "KbuBoard.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "KbuLineupData.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

// 창원과 대구의 전광판 화면. 사용자가 준 사진에서 칸 자리와 색을 재어 옮겼다 (docs/25, 27). 선수 사진은 넣지 않는다
namespace KbuPhoto
{
using namespace KbuLineup;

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

bool Real(const FSlateBrush* Brush) { return Brush && Brush->DrawAs != ESlateBrushDrawType::NoDrawType && Brush->ImageSize.X > 0; }
FString N(int32 V) { return FString::FromInt(V); }
FString Full(double V) { return FString::Printf(TEXT("%.3f"), V); }              // 0.286
FString Short(double V) { return V >= 1.0 ? FString::Printf(TEXT("%.2f"), V) : Rate(V); } // .667, 1.17

// 국내 선수 이름을 로마자로 (성, 이름). 외국인 선수는 원래 철자를 알 수 없어 쓰지 않는다
void Roman(const FString& Name, FString& Family, FString& Given)
{
	static const TMap<FString, FString> Known = {{TEXT("김"), TEXT("KIM")}, {TEXT("이"), TEXT("LEE")}, {TEXT("박"), TEXT("PARK")}, {TEXT("최"), TEXT("CHOI")}, {TEXT("정"), TEXT("JUNG")}, {TEXT("강"), TEXT("KANG")},
		{TEXT("조"), TEXT("CHO")}, {TEXT("윤"), TEXT("YOON")}, {TEXT("임"), TEXT("LIM")}, {TEXT("오"), TEXT("OH")}, {TEXT("신"), TEXT("SHIN")}, {TEXT("권"), TEXT("KWON")}, {TEXT("안"), TEXT("AHN")}, {TEXT("류"), TEXT("RYU")},
		{TEXT("문"), TEXT("MOON")}, {TEXT("구"), TEXT("KOO")}, {TEXT("손"), TEXT("SON")}, {TEXT("유"), TEXT("YOO")}, {TEXT("우"), TEXT("WOO")}, {TEXT("노"), TEXT("NOH")}, {TEXT("주"), TEXT("JOO")}, {TEXT("전"), TEXT("JEON")},
		{TEXT("고"), TEXT("KO")}, {TEXT("허"), TEXT("HEO")}, {TEXT("심"), TEXT("SHIM")}};
	static const TCHAR* First[] = {TEXT("G"), TEXT("KK"), TEXT("N"), TEXT("D"), TEXT("TT"), TEXT("R"), TEXT("M"), TEXT("B"), TEXT("PP"), TEXT("S"), TEXT("SS"), TEXT(""), TEXT("J"), TEXT("JJ"), TEXT("CH"), TEXT("K"), TEXT("T"), TEXT("P"), TEXT("H")};
	static const TCHAR* Vowel[] = {TEXT("A"), TEXT("AE"), TEXT("YA"), TEXT("YAE"), TEXT("EO"), TEXT("E"), TEXT("YEO"), TEXT("YE"), TEXT("O"), TEXT("WA"), TEXT("WAE"), TEXT("OE"), TEXT("YO"), TEXT("U"), TEXT("WO"), TEXT("WE"), TEXT("WI"), TEXT("YU"), TEXT("EU"), TEXT("UI"), TEXT("I")};
	static const TCHAR* Last[] = {TEXT(""), TEXT("K"), TEXT("K"), TEXT("K"), TEXT("N"), TEXT("N"), TEXT("N"), TEXT("T"), TEXT("L"), TEXT("K"), TEXT("M"), TEXT("L"), TEXT("L"), TEXT("L"), TEXT("P"), TEXT("L"), TEXT("M"), TEXT("P"), TEXT("P"), TEXT("T"), TEXT("T"), TEXT("NG"), TEXT("T"), TEXT("T"), TEXT("K"), TEXT("T"), TEXT("P"), TEXT("T")};
	for (int32 I = 0; I < Name.Len(); ++I)
	{
		const int32 C = int32(Name[I]) - 0xAC00;
		if (C < 0 || C >= 11172)
		{
			Family.Reset();
			Given.Reset();
			return;
		}
		const FString Sound = FString(First[C / 588]) + Vowel[C % 588 / 28] + Last[C % 28];
		if (I == 0)
		{
			const FString* Usual = Known.Find(Name.Left(1));
			Family = Usual ? *Usual : Sound;
		}
		else
		{
			Given += Sound;
		}
	}
}

// 사진에서 잰 좌표(Wide x High)를 화면 크기에 맞춰 옮겨 그린다
struct FScreen
{
	float Wide = 1, High = 1, KX = 1, KY = 1;
	TArray<FItem> Items;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	FSlateRoundedBoxBrush Dot{FLinearColor::White, 14.0f};
	FSlateRoundedBoxBrush Ring{FLinearColor::Transparent, 14.0f, Tone(0x9A7A6C), 2.0f};
	FSlateRoundedBoxBrush Pill{FLinearColor::White, 26.0f, Tone(0x7A5A60), 3.0f};
	FTally T;
	FKbuBoard B;
	UKbuSession* Session = nullptr;
	const kbu::data::LoadedPack* Pack = nullptr;
	FString Club[2], Word[2];
	const FSlateBrush* Mark[2] = {};
	const FSlateBrush* Cap[2] = {};  // 흰 모자 마크 (이 컴퓨터에만 있는 그림. 없으면 구단 로고)
	const FSlateBrush* Chest[2] = {}; // 가슴 글자 마크 (위와 같다)
	TArray<FString> Ump;

	virtual ~FScreen() = default;
	virtual void Draw() = 0;

	void Box(float X, float Y, float W, float H, const FLinearColor& Tint, const FSlateBrush* Brush = nullptr, float Lean = 0)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.At = FVector2f(X * KX, Y * KY);
		I.Size = FVector2f(W * KX, H * KY);
		I.Tint = Tint;
		I.Brush = Brush ? Brush : White;
		I.Lean = Lean;
	}

	void Shade(float X, float Y, float W, float H, uint32 Top, uint32 Bottom, int32 Steps = 12, float A = 1)
	{
		const FLinearColor P = Tone(Top, A), Q = Tone(Bottom, A);
		for (int32 I = 0; I < Steps; ++I)
		{
			const float U = FMath::RoundToFloat(H * KY * I / Steps) / KY, D = FMath::RoundToFloat(H * KY * (I + 1) / Steps) / KY;
			Box(X, Y + U, W, D - U, FMath::Lerp(P, Q, float(I) / FMath::Max(1, Steps - 1)));
		}
	}

	void Pie(float X, float Y, float R, const FLinearColor& Tint, const FSlateBrush* Brush) // 동그라미. 가로세로 배율이 달라도 둥글게
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.At = FVector2f(X * KX - R * KY, (Y - R) * KY);
		I.Size = FVector2f(2 * R * KY, 2 * R * KY);
		I.Tint = Tint;
		I.Brush = Brush;
	}

	// Y 는 글자 가운데, Em 은 사진에서 잰 글자 크기, Most 는 넘지 않을 너비. 숫자와 영문은 좁은 전광판 글꼴로
	void Text(float X, float Y, const FString& S, float Em, uint32 Color, ESide Side = ESide::Center, float Most = 1000, int32 Stroke = 0, float Lean = 0, float Alpha = 1, float Squeeze = 1)
	{
		if (S.IsEmpty())
		{
			return;
		}
		bool bPlain = true;
		for (const TCHAR C : S)
		{
			bPlain &= C < 0x100;
		}
		FItem& I = Items.AddDefaulted_GetRef();
		I.Tint = Tone(Color, Alpha);
		I.Label = S;
		const int32 Pt = FMath::Max(6, FMath::RoundToInt(Em * KY * 0.75f));
		I.Font = bPlain ? Digits(Pt) : Hangul(Pt);
		I.Font.OutlineSettings.OutlineSize = Stroke;
		I.Font.OutlineSettings.OutlineColor = I.Tint;
		I.Lean = Lean;
		I.Size = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, I.Font));
		I.ScaleX = FMath::Min(Squeeze, Most * KX / FMath::Max(1.0f, I.Size.X));
		const float W = I.Size.X * I.ScaleX;
		I.At = FVector2f(Side == ESide::Left ? X * KX : Side == ESide::Right ? X * KX - W : X * KX - W / 2, Y * KY - I.Size.Y / 2);
	}

	void Spread(float X, float Y, float W, const FString& S, float Em, uint32 Color) // 두 글자 이름은 세 글자 너비로 벌린다
	{
		if (S.Len() == 2)
		{
			Text(X, Y, S.Left(1), Em, Color, ESide::Left);
			Text(X + W, Y, S.Right(1), Em, Color, ESide::Right);
			return;
		}
		Text(X, Y, S, Em, Color, ESide::Left, S.Len() > 3 ? W * 1.3f : W);
	}

	void Fit(float X, float Y, float W, float H, const FSlateBrush* Brush, float Opacity = 1)
	{
		if (!Real(Brush))
		{
			return;
		}
		const float K = FMath::Min(W * KX / Brush->ImageSize.X, H * KY / Brush->ImageSize.Y);
		const float A = Brush->ImageSize.X * K / KX, C = Brush->ImageSize.Y * K / KY;
		Box(X + (W - A) / 2, Y + (H - C) / 2, A, C, FLinearColor(1, 1, 1, Opacity), Brush);
	}

	bool Valid(PlayerId Id) const { return Id.IsValid() && Id.value < Pack->players.size(); }
	FString Name(PlayerId Id) const { return Valid(Id) ? KbuToFString(Pack->GetPlayer(Id).nameKo) : FString(); }
	FString No(PlayerId Id) const
	{
		if (!Valid(Id))
		{
			return FString();
		}
		if (const auto Franchise = Session->Franchise(); Franchise && Id.value < Franchise->World().State().people.size() && Franchise->World().GetPerson(Id).uniform > 0)
		{
			return KbuUniform(Franchise->World().GetPerson(Id).uniform);
		}
		const int32 V = BackNumber(Pack->GetPlayer(Id).sourceId);
		if (V >= 0)
		{
			return KbuUniform(V);
		}
		return Id.value < Pack->careers.size() && Pack->careers[Id.value].uniformNumber > 0 ? KbuUniform(Pack->careers[Id.value].uniformNumber) : FString();
	}
	FString Inning(int32 Team, int32 I) const // I = 0~11. 아직 오지 않은 회는 비운다
	{
		return Reached(B, Team, I + 1) ? N(I == 11 ? T.LastColumn[Team] : T.Runs[Team].IsValidIndex(I) ? T.Runs[Team][I] : 0) : FString();
	}
	PlayerId Thrower(int32 Team) const { return Team != B.BattingTeam() && B.Pitcher.IsValid() ? B.Pitcher : T.Arm[Team]; }
	int32 Year(PlayerId Id, bool bPitching, bool bAny) const // 보여 주는 기록의 연도: 게임 안 시즌, 아직 없으면 가장 최근 실제 시즌 (Season 과 같은 차례)
	{
		const int32 Start = Pack->manifest.startYear > 0 ? Pack->manifest.startYear : 2027;
		if (const auto Franchise = Session->Franchise())
		{
			const auto* R = Franchise->Report().Find(Id);
			if (!bAny || (R && (bPitching ? R->pit.bf > 0 : R->bat.pa > 0)))
			{
				return Franchise->World().State().date.Year();
			}
		}
		return bAny ? Start - 1 : Start;
	}

	void Update(UKbuSession* InSession, const FVector2f& Size)
	{
		Session = InSession;
		const auto* Stage = Session->Stage();
		const auto Match = Session->Match();
		if (!Stage || !Match)
		{
			Items.Reset();
			return;
		}
		const FKbuBoard Live = Stage->Board();
		const bool Fresh = Items.IsEmpty() || Pack != &Match->Pack() || T.Key != Stage;
		const float X = Size.X / Wide, Y = Size.Y / High;
		if (!Fresh && X == KX && Y == KY && T.Seen == Stage->ShownEvents().size() && B.Batter == Live.Batter && B.Pitcher == Live.Pitcher && B.Inning == Live.Inning && B.bTop == Live.bTop
			&& B.Balls == Live.Balls && B.Strikes == Live.Strikes && B.Outs == Live.Outs && B.Bases == Live.Bases)
		{
			return;
		}
		KX = X;
		KY = Y;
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
					const auto& Unit = Pack->GetTeam(Teams[I]);
					const FString Key = KbuToFString((Unit.parent.IsValid() ? Pack->GetTeam(Unit.parent) : Unit).sourceId).Replace(TEXT("kbo:team_"), TEXT(""));
					Club[I] = KbuToFString(Unit.shortName);
					Word[I] = English(*Pack, Teams[I]);
					Mark[I] = Logo(*Pack, Teams[I]);
					const FSlateBrush* Own = Art(TEXT("cap_") + Key + TEXT(".png"));
					Cap[I] = Real(Own) ? Own : Mark[I];
					Own = Art(TEXT("chest_") + Key + TEXT(".png"));
					Chest[I] = Real(Own) ? Own : Mark[I];
				}
			}
			Ump = Crew(GetTypeHash(Match.Get()));
		}
		T.Update(Session);
		B = Live;
		Items.Reset();
		Draw();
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

// 창원: 원정 왼쪽·홈 오른쪽 타순(OPS), 가운데 NC 의 투수 또는 타자와 시즌 기록, 아래 점수와 심판
struct FChangwon : FScreen
{
	static constexpr uint32 Ink = 0xF4F8FB, Sky = 0x86CFEA, Night = 0x141D2B;

	FChangwon()
	{
		Wide = 1812;
		High = 995;
	}

	void Lineup(int32 Team)
	{
		const float X = Team == 0 ? 5 : 1462, W = 350;
		Shade(X, 5, W, 91, 0x1C2B42, 0x131C2A);
		Fit(X + 95, 8, 150, 84, Cap[Team]);
		Text(X + 330, 66, TEXT("OPS"), 31, Sky, ESide::Right, 80, 1);
		const bool bBatting = B.BattingTeam() == Team;
		for (int32 I = 0; I < 10; ++I)
		{
			const bool bArm = I == 9, bNow = !bArm && bBatting && T.Order[Team][I] == B.Batter;
			const PlayerId Id = bArm ? Thrower(Team) : T.Order[Team][I];
			const float Y = 125 + 55.7f * I;
			Shade(X, Y - 26, W, 52, bNow ? 0x8ADCF8 : 0x263D5C, bNow ? 0x5AA9CB : 0x172336, 10);
			if (!Id.IsValid())
			{
				continue;
			}
			const uint32 Key = bNow ? 0xE4F8FF : Sky;
			Text(X + 18, Y, PositionKey(bArm ? Position::Pitcher : T.Spot[Team][I]), 34, Key, ESide::Left, 40, 1);
			Text(X + 114, Y, No(Id), 38, Ink, ESide::Right, 50, 1);
			Text(X + 134, Y, Name(Id), 32, Ink, ESide::Left, 122);
			if (!bArm)
			{
				const auto H = Season(Session, Id, false).bat;
				Text(X + 330, Y, H.pa > 0 ? Short(H.Ops()) : FString(TEXT(".000")), 37, Key, ESide::Right, 72, 1);
			}
		}
		const TCHAR* Keys[] = {TEXT("T"), TEXT("S"), TEXT("B"), TEXT("K")};
		const int32 V[] = {T.T[Team], T.Strikes[Team], T.Balls[Team], T.K[Team]};
		for (int32 I = 0; I < 4; ++I)
		{
			const float L = X + 88 * I;
			Shade(L, 657, 86, 86, 0x355F9C, 0x24447A, 10);
			Text(L + 43, 681, Keys[I], 36, Sky, ESide::Center, 60, 1);
			Text(L + 43, 719, N(V[I]), 40, Ink, ESide::Center, 74, 1);
		}
	}

	void Card()
	{
		const int32 Home = 1;
		const bool bHits = B.BattingTeam() == Home; // NC 가 치면 타자, 지키면 투수
		const PlayerId Id = bHits ? B.Batter : Thrower(Home);
		const FSlateBrush* Back = Art(TEXT("changwon_photo.jpg"));
		Real(Back) ? Box(365, 5, 655, 613, FLinearColor::White, Back) : Shade(365, 5, 655, 613, 0x4E84BE, 0x9CCBEC, 40);
		Fit(500, 120, 480, 430, Cap[Home], 0.20f);
		if (!Valid(Id))
		{
			return;
		}
		const FString Num = No(Id);
		Text(404, 92, Num, 150, 0x7FC6EE, ESide::Left, 220, 5, 0, 0.75f);
		Text(414, 88, Num, 150, 0xFFFFFF, ESide::Left, 220, 5);
		FString Family, Given;
		if (Pack->GetPlayer(Id).origin == kbu::domain::Origin::Domestic)
		{
			Roman(Name(Id), Family, Given);
		}
		Text(412, 190, Family, 40, 0xFFFFFF, ESide::Left, 300, 2);
		Text(412, 224, Given, 40, 0xFFFFFF, ESide::Left, 300, 2);

		int32 Slot = INDEX_NONE;
		for (int32 I = 0; I < 9; ++I)
		{
			Slot = T.Order[Home][I] == Id ? I : Slot;
		}
		Shade(1020, 5, 430, 200, 0x4377B4, 0x35609A, 20);
		Text(1050, 60, bHits && Slot != INDEX_NONE ? PositionKey(T.Spot[Home][Slot]) : TEXT("P"), 46, Ink, ESide::Left, 100, 2);
		Text(1050, 119, Name(Id), 60, Ink, ESide::Left, 380);
		Shade(1020, 205, 262, 413, 0x213352, 0x1A2842, 20);
		Shade(1282, 205, 168, 413, 0x33548A, 0x2A4980, 20);
		for (const float Y : {343.0f, 480.0f})
		{
			Box(1020, Y - 1, 430, 2, Tone(0x5AA6D6));
		}
		const auto L = Season(Session, Id, !bHits);
		const auto& P = L.pit;
		const auto& H = L.bat;
		Text(1053, 180, FString::Printf(TEXT("%d시즌 기록"), Year(Id, !bHits, bHits ? H.pa > 0 : P.bf > 0)), 28, 0xB6E2F6, ESide::Left, 300);
		const FString Dash = bHits ? TEXT(".000") : TEXT("0.00");
		const TPair<const TCHAR*, FString> Pitch[] = {{TEXT("경기"), N(P.g)}, {TEXT("이닝"), FString::Printf(TEXT("%d.%d"), P.outs / 3, P.outs % 3)}, {TEXT("세이브"), N(P.sv)}, {TEXT("홀드"), N(P.hld)}, {TEXT("탈삼진"), N(P.so)}, {TEXT("사사구"), N(P.bb + P.hbp)},
			{TEXT("ERA"), P.outs > 0 ? FString::Printf(TEXT("%.2f"), P.Era()) : Dash}, {TEXT("승-패"), FString::Printf(TEXT("%d-%d"), P.w, P.l)}, {TEXT("WHIP"), P.outs > 0 ? FString::Printf(TEXT("%.2f"), P.Whip()) : Dash}};
		const TPair<const TCHAR*, FString> Swing[] = {{TEXT("경기"), N(H.g)}, {TEXT("안타"), N(H.h)}, {TEXT("홈런"), N(H.hr)}, {TEXT("타점"), N(H.rbi)}, {TEXT("도루"), N(H.sb)}, {TEXT("사사구"), N(H.bb + H.hbp)},
			{TEXT("AVG"), H.pa > 0 ? Rate(H.Avg()) : Dash}, {TEXT("OBP"), H.pa > 0 ? Rate(H.Obp()) : Dash}, {TEXT("OPS"), H.pa > 0 ? Short(H.Ops()) : Dash}};
		const auto& Cells = bHits ? Swing : Pitch;
		const float At[] = {243, 309, 379, 446, 518, 586};
		for (int32 I = 0; I < 6; ++I)
		{
			Text(1043, At[I], Cells[I].Key, 29, Sky, ESide::Left, 88);
			Text(1140, At[I], Cells[I].Value, 48, Ink, ESide::Left, 130, 1);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			Text(1366, 247 + 137 * I, Cells[6 + I].Key, 32, Sky, ESide::Center, 140, 1);
			Text(1366, 299 + 137 * I, Cells[6 + I].Value, 54, Ink, ESide::Center, 150, 1);
		}
	}

	virtual void Draw() override
	{
		Box(0, 0, Wide, High, Tone(Night));
		Card();
		Lineup(0);
		Lineup(1);

		const int32 Arm = 1 - B.BattingTeam(); // 지금 던지는 투수의 이 경기 투구
		const TCHAR* Keys[] = {TEXT("투구수"), TEXT("스트라이크"), TEXT("볼"), TEXT("탈삼진")};
		const int32 V[] = {T.T[Arm], T.Strikes[Arm], T.Balls[Arm], T.K[Arm]};
		for (int32 I = 0; I < 4; ++I)
		{
			const float X = 368 + 164.5f * I;
			Shade(X, 624, 160, 112, 0x243B5A, 0x15202F, 14);
			Box(X, 622, 160, 3, Tone(0x6FC0E4));
			Text(X + 80, 655, Keys[I], 28, Ink, ESide::Center, 140);
			Text(X + 80, 703, N(V[I]), 50, Ink, ESide::Center, 120, 1);
		}
		Shade(1026, 624, 208, 112, 0x1E2C44, 0x15202F, 14);
		if (T.Kmh > 0.0)
		{
			Text(1090, 680, N(FMath::RoundToInt(T.Kmh)), 62, Ink, ESide::Center, 110, 1);
		}
		Text(1181, 665, TEXT("SPEED"), 25, Ink, ESide::Center, 66, 1, 0.16f);
		Text(1181, 694, TEXT("km/h"), 27, Ink, ESide::Center, 66, 1, 0.16f);
		Shade(1238, 624, 219, 112, 0x2C4C88, 0x274379, 14);

		Shade(5, 745, 1452, 190, 0x1B2635, 0x121923, 16);
		const float Row[] = {822, 893};
		Box(230, 857, 830, 1, Tone(0x3E6E94, 0.6f));
		for (int32 I = 0; I < 12; ++I)
		{
			Text(257 + 68.7f * I, 773, N(I + 1), 27, 0xC6D4DE, ESide::Center, 60, 1);
		}
		const TCHAR* Heads[] = {TEXT("R"), TEXT("H"), TEXT("E"), TEXT("B"), TEXT("LOB")};
		const float At[] = {1111, 1209, 1277, 1344, 1411};
		for (int32 I = 0; I < 5; ++I)
		{
			Text(At[I], 768, Heads[I], 29, Sky, ESide::Center, 60, 1);
		}
		for (int32 Team = 0; Team < 2; ++Team)
		{
			Fit(38, Row[Team] - 25, 60, 50, Cap[Team]);
			Text(150, Row[Team], Club[Team], 38, Ink, ESide::Center, 96, !Club[Team].IsEmpty() && Club[Team][0] < 0x100 ? 1 : 0);
			for (int32 I = 0; I < 12; ++I)
			{
				Text(257 + 68.7f * I, Row[Team], Inning(Team, I), 48, Ink, ESide::Center, 60, 1);
			}
			const int32 Sum[] = {T.R[Team], T.H[Team], T.E[Team], T.B[Team], T.LOB[Team]};
			for (int32 I = 0; I < 5; ++I)
			{
				Text(At[I], Row[Team], N(Sum[I]), 48, Ink, ESide::Center, 62, 1);
			}
		}

		const TCHAR* Count[] = {TEXT("B"), TEXT("S"), TEXT("O")};
		const TCHAR* Call[] = {TEXT("H"), TEXT("E"), TEXT("FC")};
		const int32 Live[] = {FMath::Min(B.Balls, 3), FMath::Min(B.Strikes, 2), FMath::Min(B.Outs, 2)};
		for (int32 I = 0; I < 3; ++I)
		{
			const float X = 1462 + 117 * I;
			Shade(X, 745, 114, 180, 0x2F4F80, 0x223C66, 14);
			Text(X + 57, 778, Count[I], 48, Sky, ESide::Center, 80, 1);
			Text(X + 57, 857, N(Live[I]), 98, Ink, ESide::Center, 90, 3);
			Shade(X, 927, 114, 63, 0x1C2E4C, 0x182640, 6);
			Text(X + 57, 954, Call[I], 40, T.Decision == I ? Ink : 0x4E93D0, ESide::Center, 80, 1);
		}

		const float Cut[] = {5, 128, 335, 454, 656, 774, 979, 1092, 1289, 1457};
		const int32 Minutes = 18 * 60 + 30 + T.Pitches * 34 / 60; // 구장 시계와 같은 18:30 에 흐른 시간을 더한다
		const FString Crewed[] = {TEXT("CH"), Ump.IsValidIndex(0) ? Ump[0] : FString(), TEXT("1"), Ump.IsValidIndex(1) ? Ump[1] : FString(), TEXT("2"), Ump.IsValidIndex(2) ? Ump[2] : FString(),
			TEXT("3"), Ump.IsValidIndex(3) ? Ump[3] : FString(), FString::Printf(TEXT("%02d:%02d"), Minutes / 60 % 24, Minutes % 60)};
		for (int32 I = 0; I < 9; ++I)
		{
			const float W = Cut[I + 1] - Cut[I] - 4;
			Shade(Cut[I], 940, W, 48, 0x4C5257, 0x3A3F44, 6);
			Text(Cut[I] + W / 2, 963, Crewed[I], I % 2 ? 27 : 32, 0xD8DEE2, ESide::Center, W - 10, I % 2 ? 0 : 1);
		}
	}
};

// 대구: 홈(삼성) 왼쪽·원정 오른쪽 타순, 가운데 삼성 선수, 위에 주자와 상대 선수, 아래 이닝 점수
struct FDaegu : FScreen
{
	static constexpr uint32 Ink = 0xFAF4F6, Gold = 0xF6EE3C, Brown = 0x4E3226, Tan = 0x6A493C;

	FDaegu()
	{
		Wide = 1860;
		High = 1054;
	}

	void Lineup(int32 Team)
	{
		const bool bLeft = Team == 1;
		const float X = bLeft ? 0 : 1476, W = bLeft ? 350 : 384;
		const auto Match = Session->Match();
		const auto Setup = Match->Setup();
		const FString Whole = KbuToFString(Pack->GetTeam(bLeft ? Setup.home.team : Setup.away.team).nameKo);
		Shade(X, 208, W, 64, 0x684438, 0x55362C, 10);
		Text(X + W / 2, 239, Whole, 47, Ink, ESide::Center, W - 60);
		const bool bBatting = B.BattingTeam() == Team;
		for (int32 I = 0; I < 10; ++I)
		{
			const bool bArm = I == 9, bNow = bArm ? !bBatting : bBatting && T.Order[Team][I] == B.Batter;
			const PlayerId Id = bArm ? Thrower(Team) : T.Order[Team][I];
			const float Y = 304 + 63.9f * I, Cell = X + (bLeft ? 20 : 4), Body = X + (bLeft ? 58 : 46);
			Shade(X, Y - 31, Body - X, 62, bLeft ? 0x5C3A30 : 0x7C83AC, bLeft ? 0x4A2E26 : 0x5A5C84, 6);
			Text(Cell + 17, Y, bArm ? FString(TEXT("P")) : N(I + 1), 44, Ink, ESide::Center, 32, 1);
			const FLinearColor A = Tone(bLeft ? 0x1468D8 : 0x5C3A62), Z = Tone(bLeft ? 0x3440C4 : 0x4C4690);
			const FLinearColor Row = FMath::Lerp(A, Z, I / 9.0f);
			Box(Body, Y - 31, X + W - Body, 60, bNow ? Tone(0x7A1ED8) : Row);
			Box(Body, Y - 31, X + W - Body, 20, FLinearColor(1, 1, 1, bNow ? 0.10f : 0.05f));
			Box(Body, Y + 29, X + W - Body, 3, bNow ? Tone(0x4A1290) : Row * FLinearColor(0.5f, 0.5f, 0.5f, 1));
			if (!Id.IsValid())
			{
				continue;
			}
			Spread(Body + 6, Y, 114, Name(Id), 41, Ink);
			if (!bArm)
			{
				Text(X + (bLeft ? 227 : 240), Y, PositionKey(T.Spot[Team][I]), 44, 0xE6F25A, ESide::Center, 42);
				const auto H = Season(Session, Id, false).bat;
				Text(X + W - 13, Y, H.pa > 0 ? Rate(H.Avg()) : FString(TEXT(".000")), 48, Ink, ESide::Right, 66);
			}
			else if (!bBatting) // 던지고 있는 투수: 공 그림과 투구 수
			{
				const float C = X + (bLeft ? 236 : 250);
				Pie(C, Y, 15, Tone(0xF8F8F8), &Dot);
				Text(C - 6, Y, TEXT(")"), 27, 0xC03030);
				Text(C + 6, Y, TEXT("("), 27, 0xC03030);
				Text(X + (bLeft ? 297 : 316), Y, N(T.T[Team]), 50, Ink, ESide::Center, 80, 1);
			}
		}
	}

	void Plate(float X, float Y, float W, float H, const FString& S, float Em = 36) // 갈색 칸에 노란 숫자
	{
		Shade(X, Y - H / 2, W, H, 0x4A2E22, 0x5C3C30, 6);
		Text(X + W / 2, Y, S, Em, Gold, ESide::Center, W - 6, 1);
	}

	void Top()
	{
		const FSlateBrush* Item = Art(TEXT("daegu_item.jpg"));
		Shade(0, 0, 350, 206, 0x4C3024, 0x5E4034, 10);
		if (Real(Item))
		{
			Box(0, 0, 350, 206, FLinearColor::White, Item);
		}
		Box(352, 0, 238, 212, Tone(0x3E7A2C));
		if (const FSlateBrush* Field = Art(TEXT("daegu_field.png")); Real(Field))
		{
			Box(352, 0, 238, 212, FLinearColor::White, Field);
		}
		// 빈 베이스는 흰 점, 주자가 있으면 노란 불
		const FVector2f Bases[] = {{352 + 238 * 0.80f, 212 * 0.50f}, {352 + 238 * 0.5f, 212 * 0.20f}, {352 + 238 * 0.20f, 212 * 0.50f}};
		for (int32 I = 0; I < 3; ++I)
		{
			const bool bOn = B.Bases[I].IsValid();
			Pie(Bases[I].X, Bases[I].Y, bOn ? 14 : 8, Tone(bOn ? 0xFFE020 : 0xFFFFFF), &Dot);
		}

		Shade(592, 0, 878, 212, 0x5C3C30, 0x674639, 12);
		const int32 Foe = 0;
		const bool bHits = B.BattingTeam() == Foe; // 상대가 치면 상대 타자, 던지면 상대 투수
		const PlayerId Id = bHits ? B.Batter : Thrower(Foe);
		const FString Side = bHits ? TEXT("상대타자") : TEXT("상대투수");
		for (int32 I = 0; I < 4; ++I)
		{
			Text(628, 36 + 46 * I, Side.Mid(I, 1), 36, Ink);
		}
		Shade(664, 18, 126, 176, 0xE9E2F2, 0xC9C2DE, 10); // 사진 칸: 사진 대신 구단 마크
		Fit(674, 40, 106, 130, Chest[Foe]);
		Shade(810, 0, 418, 56, 0x55362A, 0x4C3026, 6);
		Shade(810, 56, 438, 156, 0x7A6062, 0x8E7A8C, 12);
		Text(820, 29, TEXT("No."), 54, Ink, ESide::Left, 80, 1);
		Text(960, 29, No(Id), 54, Ink, ESide::Center, 80, 1);
		Text(1122, 29, Name(Id), 46, Ink, ESide::Center, 190);
		const auto L = Season(Session, Id, !bHits);
		const auto& H = L.bat;
		const auto& P = L.pit;
		const FString Dash = bHits ? TEXT("0.000") : TEXT("0.00");
		const TPair<const TCHAR*, FString> Swing[] = {{TEXT("안타"), N(H.h)}, {TEXT("홈런"), N(H.hr)}, {TEXT("타점"), N(H.rbi)}, {TEXT("도루"), N(H.sb)}, {TEXT("타율"), H.pa > 0 ? Full(H.Avg()) : Dash}, {TEXT("OPS"), H.pa > 0 ? Full(H.Ops()) : Dash}};
		const TPair<const TCHAR*, FString> Pitch[] = {{TEXT("승"), N(P.w)}, {TEXT("패"), N(P.l)}, {TEXT("세이브"), N(P.sv)}, {TEXT("이닝"), Innings(P.outs)}, {TEXT("ERA"), P.outs > 0 ? FString::Printf(TEXT("%.2f"), P.Era()) : Dash}, {TEXT("삼진"), N(P.so)}};
		const auto& Cells = bHits ? Swing : Pitch;
		for (int32 I = 0; I < 6; ++I)
		{
			const float X = I < 3 ? 850 : 1056, Y = 82 + 48 * (I % 3);
			Text(X, Y, Cells[I].Key, 28, Ink, ESide::Center, 76);
			Plate(X + 48, Y, 112, 38, Cells[I].Value);
		}
		const TCHAR* Keys[] = {TEXT("CH"), TEXT("Ⅰ"), TEXT("Ⅱ"), TEXT("Ⅲ"), TEXT("LF"), TEXT("RF")};
		for (int32 I = 0; I < 6; ++I)
		{
			const float Y = 18 + 35.2f * I;
			Shade(1256, Y - 16, 60, 32, 0x7E655E, 0x6A4E44, 5);
			Text(1286, Y, Keys[I], 27, Ink, ESide::Center, 54);
			Text(1394, Y, Ump.IsValidIndex(I) ? Ump[I] : FString(), 27, Ink, ESide::Center, 110);
		}
		Shade(1472, 0, 388, 206, 0xB9A6B4, 0xA08FA6, 10);
		const FSlateBrush* Panel = Art(TEXT("daegu_panel.png")); // 실제 광고 칸. 이 컴퓨터에만 있다
		Real(Panel) ? Box(1472, 0, 388, 206, FLinearColor::White, Panel) : Fit(1520, 20, 292, 166, Chest[1]);
	}

	static FString Innings(int32 Outs) // 90⅔
	{
		return N(Outs / 3) + (Outs % 3 == 1 ? TEXT("⅓") : Outs % 3 == 2 ? TEXT("⅔") : TEXT(""));
	}

	void Card()
	{
		const int32 Home = 1;
		const bool bHits = B.BattingTeam() == Home;
		const PlayerId Id = bHits ? B.Batter : Thrower(Home);
		const FSlateBrush* Back = Art(TEXT("daegu_photo.jpg"));
		Real(Back) ? Box(353, 214, 1119, 571, FLinearColor::White, Back) : Shade(353, 214, 1119, 571, 0x1C8AE0, 0x2238C0, 40);
		Fit(400, 330, 380, 300, Chest[Home]); // 사진 자리: 가슴 글자 마크
		if (Valid(Id))
		{
			Text(812, 386, TEXT("No.") + No(Id), 100, Ink, ESide::Left, 230, 1);
			Text(1236, 364, Name(Id), 94, 0x14204A, ESide::Center, 380, 5);
			Text(1232, 358, Name(Id), 94, 0xFFFFFF, ESide::Center, 380, 1);
			const auto L = Season(Session, Id, !bHits);
			const auto& P = L.pit;
			const auto& H = L.bat;
			const FString Dash = bHits ? TEXT(".000") : TEXT("0.00");
			Box(1080, 454, 40, 46, Tone(Tan), nullptr, -0.75f);
			Shade(806, 454, 292, 46, 0x5A3A30, 0x6A493E, 6);
			Text(948, 477, bHits ? TEXT("타자 기록") : TEXT("투수 기록"), 36, Ink);
			Shade(806, 500, 654, 196, 0x5E3A5C, 0x5A44A8, 16, 0.88f);
			Box(806, 499, 654, 2, Tone(0x9A86C0));
			const TPair<const TCHAR*, FString> Pitch[] = {{TEXT("이닝"), Innings(P.outs)}, {TEXT("승"), N(P.w)}, {TEXT("SAVE"), N(P.sv)}, {TEXT("ERA"), P.outs > 0 ? FString::Printf(TEXT("%.2f"), P.Era()) : Dash}, {TEXT("패"), N(P.l)}, {TEXT("HOLD"), N(P.hld)}};
			const TPair<const TCHAR*, FString> Swing[] = {{TEXT("타율"), H.pa > 0 ? Rate(H.Avg()) : Dash}, {TEXT("안타"), N(H.h)}, {TEXT("홈런"), N(H.hr)}, {TEXT("OPS"), H.pa > 0 ? Short(H.Ops()) : Dash}, {TEXT("타점"), N(H.rbi)}, {TEXT("도루"), N(H.sb)}};
			const auto& Cells = bHits ? Swing : Pitch;
			const float Key[] = {858, 1064, 1272}, Cell[] = {908, 1112, 1330};
			for (int32 I = 0; I < 6; ++I)
			{
				const float Y = I < 3 ? 534 : 591;
				Text(Key[I % 3], Y, Cells[I].Key, 34, Ink, ESide::Center, 84);
				Plate(Cell[I % 3], Y, 96, 42, Cells[I].Value, 42);
			}
			const int32 Arm = 1 - B.BattingTeam(); // 지금 던지는 투수
			const TCHAR* Keys[] = {TEXT("T"), TEXT("B"), TEXT("S"), TEXT("K")};
			const int32 V[] = {T.T[Arm], T.Balls[Arm], T.Strikes[Arm], T.K[Arm]};
			for (int32 I = 0; I < 4; ++I)
			{
				Text(854 + 153 * I, 655, Keys[I], 42, Ink, ESide::Center, 40);
				Plate(892 + 153 * I, 655, 72, 42, N(V[I]), 42);
			}
		}
		if (T.Kmh > 0.0)
		{
			Box(372, 688, 210, 86, Tone(0x33182A, 0.92f), &Pill);
			Text(484, 731, N(FMath::RoundToInt(T.Kmh)), 60, 0xFFE830, ESide::Right, 90, 2);
			Text(502, 734, TEXT("km"), 46, 0xF0A040, ESide::Left, 60, 1);
		}
		Box(1158, 720, 330, 65, Tone(Tan), nullptr, 0.55f);
		Text(1300, 753, TEXT("Today's Record"), 42, Ink, ESide::Center, 240);
	}

	void Score()
	{
		Shade(353, 785, 1119, 68, 0x4C3026, 0x6A493E, 10);
		const TArray<FString>* Done = T.Today.Find(B.Batter.value); // 지금 타자의 오늘 타석
		for (int32 I = 0; I < 8; ++I)
		{
			const float X = 366 + 138 * I;
			Box(X, 792, 130, 54, Tone(0x3E261E, 0.55f));
			Text(X + 14, 811, N(I + 1), 32, Ink, ESide::Center, 24, 1);
			if (Done && Done->IsValidIndex(I))
			{
				Text(X + 78, 820, (*Done)[I], 32, Gold, ESide::Center, 96);
			}
		}
		Shade(353, 853, 1119, 56, 0x7C5A4C, 0x5C3E32, 8);
		for (int32 I = 0; I < 12; ++I)
		{
			Box(361 + 67 * I, 856, 2, 26, Tone(0x9A7868));
			Text(395 + 67 * I, 883, N(I + 1), 50, 0xC9B2A6, ESide::Center, 54);
		}
		const TCHAR* Heads[] = {TEXT("R"), TEXT("H"), TEXT("E"), TEXT("B")};
		const float At[] = {1213, 1288, 1362, 1437};
		for (int32 I = 0; I < 4; ++I)
		{
			Text(At[I], 883, Heads[I], 50, 0xE8904A, ESide::Center, 50, 1);
		}
		for (int32 Team = 0; Team < 2; ++Team) // 원정이 위
		{
			const float Y = Team == 0 ? 946 : 1018, U = Team == 0 ? 911 : 984;
			Shade(353, U, 1119, 70, Team == 0 ? 0x6E4C3E : 0x5E4048, Team == 0 ? 0x64443A : 0x5A3E50, 6);
			for (int32 K = 0; K < 9; ++K) // 전광판 점무늬
			{
				Box(353, U + 6 + 7 * K, 1119, 2, Tone(0x8A6858, 0.35f));
			}
			for (int32 I = 0; I < 12; ++I)
			{
				Text(395 + 67 * I, Y, Inning(Team, I), 66, Gold, ESide::Center, 60, 1);
			}
			const int32 Sum[] = {T.R[Team], T.H[Team], T.E[Team], T.B[Team]};
			for (int32 I = 0; I < 4; ++I)
			{
				Text(At[I], Y, N(Sum[I]), 66, I == 0 ? Gold : Ink, ESide::Center, 66, 1);
			}
		}
		Shade(0, 915, 350, 139, 0x54305E, 0x5C3E36, 14);
		Fit(80, 916, 200, 66, Chest[0]);
		Fit(70, 982, 220, 72, Chest[1]);

		Shade(1476, 915, 384, 139, 0x5C3C30, 0x64443A, 10);
		const TCHAR* Keys[] = {TEXT("B"), TEXT("S"), TEXT("O")};
		const TCHAR* Calls[] = {TEXT("H"), TEXT("E"), TEXT("FC")};
		const int32 Lit[] = {B.Balls, B.Strikes, B.Outs};
		const uint32 Color[] = {0x5CD62E, 0xFFC23C, 0xFF4634};
		for (int32 K = 0; K < 3; ++K)
		{
			const float Y = 943 + 40 * K;
			Text(1512, Y, Keys[K], 44, Ink, ESide::Center, 50, 2);
			for (int32 I = 0; I < (K == 0 ? 3 : 2); ++I)
			{
				const bool bOn = I < Lit[K];
				Pie(1568 + 44 * I, Y, 15, bOn ? Tone(Color[K]) : FLinearColor::White, bOn ? static_cast<const FSlateBrush*>(&Dot) : &Ring);
			}
			Text(1724, Y, Calls[K], 44, Ink, ESide::Left, 70, 2);
			const bool bOn = T.Decision == K;
			Pie(1822, Y, 15, bOn ? Tone(0xFFC23C) : FLinearColor::White, bOn ? static_cast<const FSlateBrush*>(&Dot) : &Ring);
		}
	}

	virtual void Draw() override
	{
		Box(0, 0, Wide, High, Tone(0x3A241C));
		Card();
		Top();
		Lineup(0);
		Lineup(1);
		Score();
	}
};

class SPhotoBoard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPhotoBoard) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, UKbuSession* InSession, TUniquePtr<FScreen> InScreen)
	{
		Session = InSession;
		Screen = MoveTemp(InScreen);
		SetCanTick(false);
		ForceVolatile(true);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Screen->Wide, Screen->High); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (UKbuSession* Live = Session.Get())
		{
			Screen->Update(Live, FVector2f(Geo.GetLocalSize()));
			return Screen->Paint(Geo, Out, Layer);
		}
		return Layer + 1;
	}

private:
	TWeakObjectPtr<UKbuSession> Session;
	TUniquePtr<FScreen> Screen;
};
} // namespace KbuPhoto

TSharedRef<SWidget> MakeKbuChangwonBoard(UKbuSession* Session)
{
	return SNew(KbuPhoto::SPhotoBoard, Session, MakeUnique<KbuPhoto::FChangwon>());
}

TSharedRef<SWidget> MakeKbuDaeguBoard(UKbuSession* Session)
{
	return SNew(KbuPhoto::SPhotoBoard, Session, MakeUnique<KbuPhoto::FDaegu>());
}

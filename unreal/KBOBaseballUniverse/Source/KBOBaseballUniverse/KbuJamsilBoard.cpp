#include "KbuBoard.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "KbuLineupData.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace KbuJamsil
{
using namespace KbuLineup;

// 카드 팩과 같은 계보를 쓴다. 기록 파일을 배포하지 않은 경우에도 잠실의 두 계보는 유지한다.
FString Organization(const FString& Id)
{
	static const TMap<FString, FString> Orgs = []
	{
		TMap<FString, FString> Map;
		Map.Add(TEXT("kbo:team_mbc"), TEXT("kbo:team_lg"));
		Map.Add(TEXT("kbo:team_ob"), TEXT("kbo:team_doosan"));
		for (const TCHAR* Up : {TEXT("../../records"), TEXT("../records")})
		{
			FString Json;
			TSharedPtr<FJsonObject> Root;
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			const FString File = FPaths::ConvertRelativePathToFull(FKbuCoreData::FindPackDirectory() / Up / TEXT("kbo_team_ids.json"));
			if (FFileHelper::LoadFileToString(Json, *File) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root)
				&& Root && Root->TryGetArrayField(TEXT("teams"), Rows))
			{
				for (const auto& Row : *Rows)
				{
					const TSharedPtr<FJsonObject>* Item = nullptr;
					FString Team, Org;
					if (Row->TryGetObject(Item) && (*Item)->TryGetStringField(TEXT("team_id"), Team) && (*Item)->TryGetStringField(TEXT("org_team_id"), Org))
					{
						Map.Add(Team, Org);
					}
				}
				break;
			}
		}
		return Map;
	}();
	const FString* Found = Orgs.Find(Id);
	return Found ? *Found : Id;
}

constexpr int32 Width = 2835, Height = 900;
constexpr uint32 Ink = 0xF6F6FF, Gold = 0xFFE282, Orange = 0xFF8939, Blue = 0x0677E7;
constexpr uint32 Wine = 0x742637, Navy = 0x0B1528, Rule = 0x295384;
FString N(int32 Value) { return FString::FromInt(Value); }

// 화면이 바뀔 때만 글자 크기와 위치를 잰다. 긴 이름은 글자를 버리지 않고 가로만 줄인다.
struct FItem
{
	FVector2f At, Size;
	FLinearColor Tint;
	const FSlateBrush* Brush = nullptr;
	FString Label;
	FSlateFontInfo Font;
	float ScaleX = 1, ScaleY = 1;
};

struct FPanel
{
	TArray<FItem> Items;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

	void Box(int32 X, int32 Y, int32 W, int32 H, uint32 Color, const FSlateBrush* Brush = nullptr, float Alpha = 1)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.At = FVector2f(X, Y);
		I.Size = FVector2f(W, H);
		I.Tint = FLinearColor(FColor(Color >> 16, (Color >> 8) & 255, Color & 255));
		I.Tint.A = Alpha;
		I.Brush = Brush ? Brush : White;
	}

	void Frame(int32 X, int32 Y, int32 W, int32 H, uint32 Color, int32 D = 3)
	{
		Box(X, Y, W, D, Color);
		Box(X, Y + H - D, W, D, Color);
		Box(X, Y + D, D, H - D * 2, Color);
		Box(X + W - D, Y + D, D, H - D * 2, Color);
	}

	enum class EType { Normal, Name, Left, Banner, Slogan };

	void Text(int32 X, int32 Y, int32 W, int32 H, const FString& S, int32 Pt, uint32 Color = Ink, EType Type = EType::Normal)
	{
		if (S.IsEmpty()) return;
		if (Type == EType::Name && S.Len() == 2)
		{
			Text(X, Y, W / 2, H, S.Left(1), Pt, Color);
			Text(X + W / 2, Y, W / 2, H, S.Right(1), Pt, Color);
			return;
		}
		Box(X, Y, W, H, Color);
		FItem& I = Items.Last();
		I.Brush = nullptr;
		I.Label = S;
		const bool Banner = Type == EType::Banner;
		I.Font = Hangul(FMath::RoundToInt(Pt * 1.16f));
		// 같은 색으로 획을 보강한다. 작은 숫자의 속공간은 남긴다.
		const int32 Stroke = Banner ? 3 : Pt >= 50 ? 2 : 1;
		I.Font.OutlineSettings.OutlineSize = Stroke;
		I.Font.OutlineSettings.OutlineColor = I.Tint;
		if (Type == EType::Slogan) I.Font.SkewAmount = 0.22f;
		I.Size = FVector2f(Measure->Measure(S, I.Font));
		const float Fit = (W - 2.f * (Stroke + 2)) / FMath::Max(1.f, I.Size.X);
		I.ScaleX = Banner ? Fit : FMath::Min(Type == EType::Slogan ? 1.35f : 1.f, Fit);
		I.ScaleY = FMath::Min(1.f, H * (Banner ? 1.55f : 1.26f) / FMath::Max(1.f, I.Size.Y));
		I.At += FVector2f(Type == EType::Left ? Stroke + 2.f : (W - I.Size.X * I.ScaleX) / 2, (H - I.Size.Y * I.ScaleY) / 2);
	}

	void Picture(int32 X, int32 Y, int32 W, int32 H, const FSlateBrush* Brush, float Opacity = 1)
	{
		if (!Brush) return;
		const FVector2f Size(Brush->GetImageSize());
		if (Size.X <= 0 || Size.Y <= 0) return;
		const double Scale = FMath::Min(W / Size.X, H / Size.Y);
		const int32 A = FMath::RoundToInt(Size.X * Scale), B = FMath::RoundToInt(Size.Y * Scale);
		Box(X + (W - A) / 2, Y + H - B, A, B, 0xFFFFFF, Brush, Opacity);
	}

	// 같은 층의 그림은 재질별로 묶여 그린 순서가 바뀌므로, 재질이 바뀔 때마다 층을 올린다. 글자는 맨 위층
	int32 Paint(const FGeometry& Geo, FSlateWindowElementList& Out, int32 Layer) const
	{
		int32 TextLayer = Layer + 1;
		const FSlateBrush* Last = nullptr;
		for (const FItem& I : Items)
		{
			TextLayer += I.Brush && I.Brush != Last ? 1 : 0;
			Last = I.Brush ? I.Brush : Last;
		}
		Last = nullptr;
		for (const FItem& I : Items)
		{
			Layer += I.Brush && I.Brush != Last ? 1 : 0;
			Last = I.Brush ? I.Brush : Last;
			const auto G = Geo.ToPaintGeometry(I.Size, FSlateLayoutTransform(I.At), FSlateRenderTransform(FScale2D(I.ScaleX, I.ScaleY)), FVector2f::ZeroVector);
			if (I.Brush)
			{
				FSlateDrawElement::MakeBox(Out, Layer, G, I.Brush, ESlateDrawEffect::None, I.Tint);
			}
			else
			{
				FSlateDrawElement::MakeText(Out, TextLayer, G, I.Label, I.Font, ESlateDrawEffect::None, I.Tint);
			}
		}
		return TextLayer;
	}
};

struct FScreen : FPanel
{
	bool Bears = false;
	FTally T;
	FKbuBoard B;
	int32 Bat = 0, Field = 1;
	FString Club[2], Word[2];
	const FSlateBrush* Mark[2] = {};
	TArray<FString> Ump;
	const kbu::data::LoadedPack* Pack = nullptr;
	PlayerId Batter, Pitcher;
	int32 BatterNo = -1, PitcherNo = -1;
	kbu::stats::BattingStats Hit;
	kbu::stats::PitchingStats Arm;

	FString Name(PlayerId Id) const
	{
		return Id.IsValid() && Id.value < Pack->players.size() ? KbuToFString(Pack->GetPlayer(Id).nameKo) : FString();
	}

	int32 Number(UKbuSession* Session, PlayerId Id) const
	{
		if (!Id.IsValid() || Id.value >= Pack->players.size()) return -1;
		if (const auto Franchise = Session->Franchise(); Franchise && Id.value < Franchise->World().State().people.size())
		{
			const int32 No = Franchise->World().GetPerson(Id).uniform;
			return No > 0 ? No : -1;
		}
		if (Id.value < Pack->careers.size() && Pack->careers[Id.value].uniformNumber > 0)
			return Pack->careers[Id.value].uniformNumber;
		return BackNumber(Pack->GetPlayer(Id).sourceId);
	}

	void Player(PlayerId Id, int32 No, int32 X, int32 Y, int32 W, int32 H, int32 NX, int32 NY, int32 NW, int32 NH)
	{
		if (!Id.IsValid() || Id.value >= Pack->players.size()) return;
		const auto& Source = Pack->GetPlayer(Id).sourceId;
		const bool IsArm = Id == Pitcher;
		if (const auto* Photo = Face(Source))
		{
			if (IsArm)
			{
				if (Bears) Picture(2050, 0, 390, 258, Mark[Field], 0.10f);
				else Picture(1870, 242, 365, 228, Mark[Field], 0.115f);
			}
			else
			{
				if (Bears) Picture(745, 50, 295, 188, Mark[Bat], 0.16f);
				else Picture(610, 254, 250, 194, Mark[Bat], 0.20f);
			}
			Picture(X, Y, W, H, Photo);
		}
		else
		{
			Picture(X, Y, W, H, Mark[IsArm ? Field : Bat], 0.13f);
			if (IsArm && No >= 0) Text(X, Y, W, H, N(No), H / 4, Ink);
			if (IsArm) return; // 사진 자리와 이름 옆에 같은 번호가 두 번 나오지 않게 한다.
		}
		if (No >= 0) Text(NX, NY, NW, NH, N(No), NH / 2, Ink, IsArm ? EType::Normal : EType::Left);
	}

	void Order(int32 Team)
	{
		const int32 W = Bears ? 363 : 420, X = Team ? Width - W : 0;
		const int32 Start = Bears ? 60 : 240, Step = Bears ? 56 : 66;
		Box(X, Bears ? 0 : Start, W, Step * 10 + (Bears ? 60 : 0), Bears ? Navy : 0x17151D);
		if (Bears)
		{
			Box(X, 0, W, 60, 0xE4E7F7);
			Text(X, 0, W, 60, Word[Team], 52, 0x991939, EType::Banner);
		}
		for (int32 J = 0; J < 10; ++J)
		{
			const bool P = J == 9;
			const PlayerId Id = P ? T.Arm[Team] : T.Order[Team][J];
			const bool Active = Id.IsValid() && (P ? Team == Field : Team == Bat && Id == Batter);
			const int32 Y = Start + Step * J;
			Box(X, Y, Bears ? W * 2 / 3 : W, 2, Bears ? 0x3285C5 : 0x36242D);
			if (Active)
			{
				if (Bears) Box(X, Y, W, Step, 0x005ABA);
				else Frame(X, Y, W, Step, P ? Orange : 0x96ADFF, 6);
			}
			Text(X + 6, Y, 44, Step, P ? FString(TEXT("P")) : N(J + 1), Bears ? 30 : 36);
			Text(X + 52, Y, W - 150, Step, Name(Id), Bears ? 31 : 35, Ink, EType::Name);
			const FString Spot = P ? (Id.IsValid() ? N(T.T[Team]) : FString()) : FString(PositionKey(T.Spot[Team][J]));
			Text(X + W - 94, Y, 88, Step, Spot, Bears ? 28 : 34, P && !Bears ? Orange : Ink);
		}
	}

	void Score()
	{
		const int32 Y = Bears ? 620 : 0, Head = Bears ? 56 : 84, Row = 78;
		const int32 Teams = Bears ? 225 : 420, Count = Bears ? 12 : 11, Cell = Bears ? 134 : 129;
		const int32 First = FMath::Max(1, B.Inning - Count + 1);
		const int32 Total = Teams + Count * Cell, End = Bears ? 2472 : 2415, Col = (End - Total) / 4;
		Box(0, Y, End, Head, Bears ? 0x102141 : 0x9F1334);
		Text(0, Y, Teams, Head, TEXT("TEAM"), Bears ? 31 : 46);
		for (int32 J = 0; J < Count; ++J)
			Text(Teams + J * Cell, Y, Cell, Head, N(First + J), Bears ? 30 : 45);
		for (int32 K = 0; K < 4; ++K)
		{
			const int32 X = Total + Col * K;
			Box(X, Y, Col, Head + 2 * Row, Bears ? (K ? 0x132747 : Navy) : (K % 2 ? 0x421524 : 0x601627));
			Frame(X, Y, Col, Head + 2 * Row, Bears ? Rule : Wine, 2);
			Text(X, Y, Col, Head, FString::Chr(TEXT("RHEB")[K]), Bears ? 30 : 44, Bears ? 0x4BA9F6 : Gold);
		}
		for (int32 Team = 0; Team < 2; ++Team)
		{
			const int32 Top = Y + Head + Row * Team;
			Box(0, Top, End, 3, Bears ? Rule : Wine);
			if (Bears && Mark[Team]) Picture(36, Top + 3, Teams - 56, Row - 6, Mark[Team]);
			else
			{
				const int32 Pad = !Bears && Mark[Team] ? 144 : 22;
				if (!Bears) Picture(30, Top + 2, 112, Row - 4, Mark[Team]);
				Text(Pad, Top, Teams - Pad - 20, Row, Club[Team], 43);
			}
			if (Team == Bat)
			{
				if (Bears) Box(0, Top, 32, Row, 0xF21B48);
				else Frame(0, Top, Teams, Row, Orange, 6);
				Frame(Teams + (B.Inning - First) * Cell, Top, Cell, Row, Bears ? Blue : Orange, 6);
			}
			for (int32 J = 0; J < Count && Reached(B, Team, First + J); ++J)
			{
				const int32 Index = First + J - 1;
				Text(Teams + J * Cell, Top, Cell, Row, N(T.Runs[Team].IsValidIndex(Index) ? T.Runs[Team][Index] : 0), 47);
			}
			const int32 Totals[] = {T.R[Team], T.H[Team], T.E[Team], T.B[Team]};
			for (int32 K = 0; K < 4; ++K)
				Text(Total + K * Col, Top, Col, Row, N(Totals[K]), 46, !Bears || !K ? Gold : Ink);
		}
	}

	void Lamps()
	{
		const int32 Values[] = {B.Balls, B.Strikes, B.Outs};
		const uint32 Colors[] = {0x14D86A, 0xFFCC25, 0xFC193F};
		const TCHAR* Results[] = {TEXT("H"), TEXT("E"), TEXT("FC")};
		for (int32 J = 0; J < 3; ++J)
		{
			const FString Key = FString::Chr(TEXT("BSO")[J]);
			const bool Lit = T.Decision == J && T.LastThrower == Pitcher;
			if (Bears)
			{
				const int32 X = 2472 + J * 121;
				Text(X, 620, 121, 56, Key, 32, Colors[J]);
				Text(X, 676, 121, 98, N(Values[J]), 66, Colors[J]);
				Text(X, 774, 64, 58, Results[J], 26);
				Text(X + 65, 774, 50, 58, TEXT("●"), 32, Lit ? Colors[J] : Rule);
			}
			else
			{
				const int32 Y = 12 + 72 * J;
				Text(2418, Y, 62, 72, Key, 42);
				for (int32 L = 0; L < (J ? 2 : 3); ++L)
					Text(2480 + L * 64, Y, 64, 72, L < Values[J] ? TEXT("●") : TEXT("○"), 45, L < Values[J] ? Colors[J] : Ink);
				Text(2676, Y, 88, 72, Results[J], 39);
				Text(2764, Y, 66, 72, Lit ? TEXT("●") : TEXT("○"), 45, Lit ? Colors[J] : Ink);
			}
		}
	}

	void Band()
	{
		if (Bears)
		{
			Box(0, 832, Width, 68, 0x102040);
			Text(12, 832, 220, 68, TEXT("TODAY"), 30);
			Box(1335, 0, 290, 470, 0x142E5D);
			Text(1340, 100, 280, 70, TEXT("PITCH COUNT"), 26);
			Box(1348, 319, 264, 48, Blue);
		}
		else
		{
			Frame(420, 740, 427, 160, Wine);
			Frame(847, 740, 350, 160, Wine);
		}
		const TCHAR* Roles[] = {TEXT("CH"), TEXT("Ⅰ"), TEXT("Ⅱ"), TEXT("Ⅲ"), TEXT("LF"), TEXT("RF")};
		for (int32 J = 0; J < 6; ++J)
		{
			const int32 X = Bears ? 1635 + 200 * J : 425 + (J % 2) * 210;
			const int32 Y = Bears ? 840 : 745 + (J / 2) * 50;
			if (Bears) Box(X, Y, 55, 50, 0x164381);
			Text(X, Y, 55, 50, Roles[J], 23);
			if (Ump.IsValidIndex(J)) Text(X + 56, Y, 142, 50, Ump[J], 25);
		}
		const int32 Counts[] = {T.Balls[Field], T.Strikes[Field], T.T[Field], T.K[Field]};
		for (int32 J = 0; J < 4; ++J)
		{
			const int32 X = Bears ? 1345 + J % 2 * 140 : 861 + J % 2 * 169;
			const int32 Y = Bears ? 175 + J / 2 * 63 : 757 + J / 2 * 70;
			Box(X, Y, 51, 53, Bears ? 0x0465BD : 0xBAB9C6);
			Text(X, Y, 51, 53, FString::Chr(TEXT("BSTK")[J]), 31, Bears ? Ink : J == 3 ? 0xBB1334 : 0x231F2B);
			if (Pitcher.IsValid()) Text(X + 53, Y, Bears ? 83 : 105, 53, N(Counts[J]), 33, !Bears && J == 3 ? Orange : Ink);
		}
		if (Bears) Text(1348, 319, 264, 48, TEXT("SPEED"), 28);
		else
		{
			Text(1200, 744, 260, 46, TEXT("Speed"), 27);
			Text(1335, 853, 120, 45, TEXT("km/h"), 24);
		}
		if (T.LastThrower == Pitcher && T.Kmh > 0)
			Text(Bears ? 1345 : 1200, Bears ? 370 : 790, 260, Bears ? 100 : 64, N(FMath::RoundToInt(T.Kmh)), Bears ? 55 : 41);
	}

	void Batting()
	{
		const int32 X = Bears ? 1092 : 888, W = Bears ? 225 : 288;
		const int32 Y = Bears ? 54 : 253, H = Bears ? 52 : 69;
		const TCHAR* Labels[] = {TEXT("타율"), TEXT("타수"), TEXT("안타"), TEXT("홈런"), TEXT("타점"), TEXT("도루"), TEXT("OPS")};
		FString Avg = Hit.ab ? FString::Printf(TEXT("%.3f"), Hit.Avg()) : FString();
		if (!Bears && Avg.StartsWith(TEXT("0."))) Avg.RightChopInline(1);
		const FString Values[] = {Avg, N(Hit.ab), N(Hit.h), N(Hit.hr), N(Hit.rbi), N(Hit.sb),
			Hit.ab ? FString::Printf(TEXT("%.3f"), Hit.Ops()) : FString()};
		const int32 Sequence[] = {2, 3, 4, 5, 0, 6};
		if (Bears) Box(X, Y, 175, H, 0x034993);
		Text(X, Y, 175, H, TEXT("SEASON"), 26);
		for (int32 J = 0; J < 6; ++J)
		{
			const int32 K = Bears ? Sequence[J] : J, Top = Y + (J + 1) * H;
			Box(X, Top, W, 2, Bears ? Rule : 0x554851);
			Text(X, Top, W / 2 - 20, H, Labels[K], Bears ? 27 : 32);
			if (Hit.g || Hit.pa) Text(X + W / 2 - 20, Top, W / 2 + 20, H, Values[K], Bears ? 29 : 37);
		}
	}

	void Pitching()
	{
		const TCHAR* Labels[] = {TEXT("승"), TEXT("패"), TEXT("홀드"), TEXT("세이브"), TEXT("ERA"), TEXT("탈삼진"), TEXT("이닝")};
		const FString Values[] = {N(Arm.w), N(Arm.l), N(Arm.hld), N(Arm.sv), Arm.outs ? FString::Printf(TEXT("%.2f"), Arm.Era()) : FString(TEXT("-")), N(Arm.so), KbuToFString(Arm.IpText())};
		const bool Has = Arm.g || Arm.bf || Arm.outs;
		if (Bears)
		{
			// 사진의 흰 어깨를 가리고 그 위에 기록을 그린다. 글자는 모두 별도 상위 층이다.
			Box(2010, 204, 462, 416, 0x082B5A);
			Box(2010, 207, 190, 53, 0x034993);
		}
		Text(Bears ? 2010 : 2200, Bears ? 207 : 446, 190, 53, TEXT("SEASON"), 27, Bears ? Ink : 0xFF829F);
		for (int32 J = 0; J < (Bears ? 7 : 6); ++J)
		{
			if (Bears)
			{
				const int32 W = J < 4 ? 114 : 152, X = 2010 + (J < 4 ? J : J - 4) * W, Y = J < 4 ? 260 : 418;
				Box(X, Y, W, 53, 0x034387);
				Text(X, Y, W, 53, Labels[J], 26);
				if (Has || J != 6) Text(X, Y + 53, W, 92, Values[J], 39);
			}
			else
			{
				const int32 X = 1848 + J % 2 * 278, Y = 502 + J / 2 * 78;
				Box(X, Y, 272, 70, 0x23121D);
				Frame(X, Y, 272, 70, 0xBC5169);
				Text(X + 6, Y, 126, 70, Labels[J], 29);
				Text(X + 133, Y, 132, 70, Values[J], 36);
			}
		}
	}

	void TwinsLayout()
	{
		Box(0, 0, Width, Height, 0x19151B);
		Box(420, 240, 1020, 500, 0x181A20);
		Box(1440, 240, 975, 500, 0x4B1024);
		Player(Batter, BatterNo, 472, 263, 222, 277, 472, 540, 158, 83);
		Text(472, 623, 399, 100, Name(Batter), 53, Ink, EType::Left);
		Text(1190, 252, 243, 66, TEXT("오늘의 기록"), 29, Gold);
		Box(1190, 319, 243, 2, 0x554851);
		if (const auto* Results = T.Today.Find(Batter.value))
		{
			const int32 First = FMath::Max(0, Results->Num() - 7);
			for (int32 J = First; J < Results->Num(); ++J)
				Text(1190, 324 + (J - First) * 58, 243, 58, (*Results)[J], 30, Ink, EType::Name);
		}
		Player(Pitcher, PitcherNo, 1440, 240, 408, 500, 2220, 248, 180, 106);
		Text(1870, 352, 524, 92, Name(Pitcher), 55, Ink, EType::Name);
		Text(1470, 744, 925, 150, TEXT("승리를 향해, 하나의 트윈스!"), 56, 0x70303C, EType::Slogan);
	}

	void BearsLayout()
	{
		Box(0, 0, Width, Height, Navy);
		Box(363, 0, 1262, 620, 0x101C2F);
		Player(Batter, BatterNo, 402, 7, 222, 277, 402, 284, 155, 76);
		Text(402, 360, 645, 100, Name(Batter), 58, Ink, EType::Left);
		Text(403, 475, 1180, 140, TEXT("두산베어스"), 77, 0x2C3C55, EType::Slogan);
		Box(1625, 0, 847, 620, 0x082B5A);
		for (int32 J = 0; J < 48; ++J)
		{
			Box(1625 + J * 17, 0, 17, 620, 0x0462DD, nullptr, (48 - J) / 55.f);
		}
		Player(Pitcher, PitcherNo, 1625, 54, 454, 566, 1630, 0, 182, 143);
		Text(1975, 43, 450, 130, Name(Pitcher), 64, Ink, EType::Name);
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
		const FKbuBoard& Now = Stage->Board();
		if (!Items.IsEmpty() && Pack == &Match->Pack() && T.Key == Stage && T.Seen == Stage->ShownEvents().size() &&
			B.Batter == Now.Batter && B.Pitcher == Now.Pitcher && B.Inning == Now.Inning && B.bTop == Now.bTop &&
			B.Balls == Now.Balls && B.Strikes == Now.Strikes && B.Outs == Now.Outs)
			return;

		const bool Fresh = Pack != &Match->Pack() || T.Key != Stage || Items.IsEmpty();
		if (Fresh)
		{
			T = FTally();
			Pack = &Match->Pack();
			const auto Setup = Match->Setup();
			const kbu::TeamId Teams[] = {Setup.away.team, Setup.home.team};
			for (int32 J = 0; J < 2; ++J)
			{
				const auto Id = Teams[J];
				if (!Id.IsValid() || Id.value >= Pack->teams.size()) continue;
				Club[J] = KbuToFString(Pack->GetTeam(Id).shortName);
				Mark[J] = Logo(*Pack, Id);
				Word[J] = English(*Pack, Id);
				int32 Space;
				if (Word[J].FindLastChar(TEXT(' '), Space)) Word[J] = Word[J].Mid(Space + 1);
			}
			Ump = Crew(GetTypeHash(Match.Get()));
		}
		T.Update(Session);
		B = Now;
		Bat = B.BattingTeam();
		Field = 1 - Bat;
		const PlayerId Current = T.Arm[Field].IsValid() ? T.Arm[Field] : B.Pitcher;
		if (Fresh || Batter != B.Batter)
		{
			Hit = Season(Session, B.Batter, false).bat;
			BatterNo = Number(Session, B.Batter);
		}
		if (Fresh || Pitcher != Current)
		{
			Arm = Season(Session, Current, true).pit;
			PitcherNo = Number(Session, Current);
		}
		Batter = B.Batter;
		Pitcher = Current;
		Items.Reset();
		if (Bears) BearsLayout();
		else TwinsLayout();
		Order(0);
		Order(1);
		Score();
		Lamps();
		Band();
		Batting();
		Pitching();
	}
};

class SJamsilBoard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SJamsilBoard) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, UKbuSession* InSession, EKbuJamsilHome Home)
	{
		Session = InSession;
		Panel.Bears = Home == EKbuJamsilHome::Bears;
		SetCanTick(false);
		ForceVolatile(true);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Width, Height); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (auto* Live = Session.Get())
		{
			Panel.Update(Live);
			return Panel.Paint(Geo, Out, Layer);
		}
		return Layer + 1;
	}

private:
	TWeakObjectPtr<UKbuSession> Session;
	mutable FScreen Panel;
};
}

EKbuJamsilHome KbuJamsilHome(const UKbuSession* Session)
{
	if (!Session || !Session->Match()) return EKbuJamsilHome::Other;
	const auto& Pack = Session->Match()->Pack();
	const auto Id = Session->Match()->Setup().home.team;
	if (!Id.IsValid() || Id.value >= Pack.teams.size()) return EKbuJamsilHome::Other;
	const auto& Team = Pack.GetTeam(Id);
	const auto& Parent = Team.parent.IsValid() ? Pack.GetTeam(Team.parent) : Team;
	const FString Org = KbuJamsil::Organization(KbuToFString(Parent.sourceId));
	if (Org == TEXT("kbo:team_lg")) return EKbuJamsilHome::Twins;
	if (Org == TEXT("kbo:team_doosan")) return EKbuJamsilHome::Bears;
	return EKbuJamsilHome::Other;
}

TSharedRef<SWidget> MakeKbuJamsilBoard(UKbuSession* Session, EKbuJamsilHome Home)
{
	return SNew(KbuJamsil::SJamsilBoard, Session, Home);
}

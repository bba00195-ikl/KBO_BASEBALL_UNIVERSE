#include "KbuParkBoards.h"

#include "Components/WidgetComponent.h"
#include "GameFramework/Actor.h"
#include "KbuBoardPanel.h"
#include "Widgets/SLeafWidget.h"

namespace KbuParkBoards
{
using namespace KbuLineup;
constexpr uint32 WhiteInk = 0xFFFFFF, Red = 0xE0202C, Pink = 0xC01050, Gold = 0xFFDC42;
constexpr uint32 Lights[] = {0x24CF74, Gold, 0xFF3246};
enum class EFace { Center, Left, Right, Big, Main, Strip, Lower, Hitter, Thrower };

FString N(int32 V) { return FString::FromInt(V); }
FString Rate(double V)
{
	const FString S = FString::Printf(TEXT("%.3f"), V);
	return S.StartsWith(TEXT("0")) ? S.Mid(1) : S;
}

// 같은 구장의 모든 면은 재생 중 공개된 이벤트만 한 번 집계한다.
struct FGame
{
	const kbu::data::LoadedPack* Pack = nullptr;
	FKbuBoard B;
	FTally T;
	int32 Bat = 0, Field = 1, Revision = 0;
	PlayerId Pitcher;
	FString Club[2];
	const FSlateBrush* Mark[2] = {};
	uint32 AwayColor = 0x2A45C8;
	TMap<uint32, kbu::stats::BattingStats> Stats;
	TMap<uint32, FString> Numbers;
	kbu::stats::PitchingStats Arm;

	bool Valid(PlayerId Id) const { return Id.IsValid() && Id.value < Pack->players.size(); }
	FString Name(PlayerId Id) const { return Valid(Id) ? KbuToFString(Pack->GetPlayer(Id).nameKo) : FString(); }
	FString No(PlayerId Id) const { return Numbers.FindRef(Id.value); }
	FString Speed() const { return T.LastThrower == Pitcher && T.Kmh > 0 ? N(FMath::RoundToInt(T.Kmh)) : FString(); }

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

	void Remember(UKbuSession* Session, PlayerId Id, bool Hitter)
	{
		if (!Valid(Id)) return;
		if (!Numbers.Contains(Id.value))
		{
			const int32 V = Number(Session, Id);
			Numbers.Add(Id.value, V > 0 ? N(V) : FString());
		}
		if (Hitter && !Stats.Contains(Id.value)) Stats.Add(Id.value, Season(Session, Id, false).bat);
	}

	bool Update(UKbuSession* Session)
	{
		const auto* Stage = Session->Stage();
		const auto Match = Session->Match();
		if (!Stage || !Match) return false;
		const auto& Now = Stage->Board();
		if (Pack != &Match->Pack() || T.Key != Stage)
		{
			T = FTally();
			Pack = &Match->Pack();
			Stats.Reset();
			Numbers.Reset();
			const auto Setup = Match->Setup();
			const kbu::TeamId Teams[] = {Setup.away.team, Setup.home.team};
			for (int32 I = 0; I < 2; ++I)
			{
				const auto Id = Teams[I];
				if (!Id.IsValid() || Id.value >= Pack->teams.size()) return false;
				const auto& Team = Pack->GetTeam(Id);
				Club[I] = KbuToFString(Team.shortName);
				Mark[I] = Logo(*Pack, Id);
				if (!I)
				{
					const auto* Kit = Pack->appearance.FindKit(Team.sourceId);
					AwayColor = Kit ? Kit->primary : 0x2A45C8;
				}
			}
		}
		else if (T.Seen == Stage->ShownEvents().size() && B.Batter == Now.Batter && B.Pitcher == Now.Pitcher &&
			B.Inning == Now.Inning && B.bTop == Now.bTop && B.Balls == Now.Balls && B.Strikes == Now.Strikes &&
			B.Outs == Now.Outs && B.Bases == Now.Bases) return true;

		T.Update(Session);
		B = Now;
		Bat = B.BattingTeam();
		Field = 1 - Bat;
		Pitcher = T.Arm[Field].IsValid() ? T.Arm[Field] : B.Pitcher;
		for (int32 I = 0; I < 2; ++I)
		{
			for (auto Id : T.Order[I]) Remember(Session, Id, true);
			Remember(Session, T.Arm[I], false);
		}
		Remember(Session, B.Batter, true);
		Remember(Session, Pitcher, false);
		Arm = Season(Session, Pitcher, true).pit;
		++Revision;
		return true;
	}
};

struct FLayout : KbuBoardPanel::FPanel
{
	const FGame& G;
	const FTally& T;
	const FKbuBoard& B;
	int32 Bat, Field;
	explicit FLayout(const FGame& Game)
		: G(Game), T(G.T), B(G.B), Bat(G.Bat), Field(G.Field) {}

	void LogoAt(int32 Team, int32 X, int32 Y, int32 W, int32 H)
	{
		if (G.Mark[Team]) Picture(X, Y, W, H, G.Mark[Team]);
		else Text(X, Y, W, H, G.Club[Team], H / 2);
	}

	FString Title(PlayerId Id) const { return (G.No(Id) + TEXT("  ") + G.Name(Id)).TrimStartAndEnd(); }

	void Order(int32 Team, int32 X, int32 W, int32 Row, bool Big, bool Dome)
	{
		const int32 Col = Big ? W * 54 / 100 : W;
		LogoAt(Team, X, 6, W, 82);
		const uint32 Accent = Dome ? Pink : Red;
		Box(X, 96, W, 44, Accent);
		Text(X, 96, Col, 44, Dome ? TEXT("타순      수비     선수명       AVG") : TEXT("타순      수비     선수명       OPS"), 24);
		if (Big) Text(X + Col, 96, W - Col, 44, TEXT("오늘의 기록"), 25);
		for (int32 I = 0; I < (Big || Dome ? 10 : 9); ++I)
		{
			const auto Id = I == 9 ? T.Arm[Team] : T.Order[Team][I];
			const int32 Y = 140 + I * Row;
			if (Id.IsValid() && Team == Bat && Id == B.Batter) Box(X, Y, W, Row, Accent);
			else Box(X, Y + Row - 2, W, 2, 0x38353D);
			Text(X, Y, Col / 10, Row, I == 9 ? FString(TEXT("P")) : N(I + 1), 29);
			Text(X + Col / 10, Y, Col * 14 / 100, Row, G.No(Id), 25, 0xD9D3DD);
			Text(X + Col * 24 / 100, Y, Col * 14 / 100, Row, I == 9 ? TEXT("P") : PositionKey(T.Spot[Team][I]), 26);
			Text(X + Col * 38 / 100, Y, Col * 39 / 100, Row, G.Name(Id), 33, WhiteInk, EType::Name);
			if (const auto* S = G.Stats.Find(Id.value); S && S->pa)
				Text(X + Col * 77 / 100, Y, Col * 23 / 100, Row, Rate(Dome ? S->Avg() : S->Ops()), 29);
			if (!Big) continue;
			const int32 Cell = (W - Col) / 6;
			if (const auto* Today = T.Today.Find(Id.value))
				for (int32 J = 0; J < FMath::Min(6, Today->Num()); ++J)
					Text(X + Col + Cell * J, Y, Cell, Row, (*Today)[J], 22);
		}
	}

	void Score(int32 X, int32 Y, int32 W, int32 Row, int32 Count, bool Strip = false)
	{
		const int32 First = FMath::Max(1, B.Inning - Count + 1);
		const int32 Columns = Count + (Strip ? 5 : 4);
		const int32 Cell = W / (Columns + 3), Pad = W - Cell * Columns;
		for (int32 I = 0; I < 2; ++I)
		{
			const int32 Top = Y + Row * (I + 1);
			if (Strip && I) Box(X, Top, Pad, Row, Red);
			Picture(X, Top, Row * 2, Row, G.Mark[I]);
			Text(X + Row * 2, Top, Pad - Row * 2, Row, G.Club[I], Row * 2 / 3);
		}
		for (int32 J = 0; J < Columns; ++J)
		{
			const int32 L = X + Pad + J * Cell;
			const bool Current = J < Count && First + J == B.Inning;
			const bool Hot = Current || J == Count;
			if (Hot) Box(L, Y, Cell - 2, Row, Red);
			Text(L, Y, Cell, Row, J < Count ? N(First + J) : FString::Chr(TEXT("RHEBL")[J - Count]),
				Row * 2 / 3, Strip && !Hot && J < Count && First + J > B.Inning ? 0xA39AB5 : WhiteInk);
			for (int32 I = 0; I < 2; ++I)
			{
				const int32 Top = Y + (I + 1) * Row;
				if (Strip) Box(L, Top, Cell - 2, Row - 1, 0xF5F4FF);
				if (Current && I == Bat) Frame(L, Top, Cell - 2, Row, Red, 4);
				if (J < Count && !Reached(B, I, First + J)) continue;
				const int32 K = First + J - 1;
				const int32 Totals[] = {T.R[I], T.H[I], T.E[I], T.B[I], T.LOB[I]};
				const int32 V = J >= Count ? Totals[J - Count] : T.Runs[I].IsValidIndex(K) ? T.Runs[I][K] : 0;
				Text(L, Top, Cell, Row, N(V), Row * 3 / 4, Strip ? (J == Count ? Red : 0x151426) : WhiteInk);
			}
		}
	}

	// 부채꼴과 내야선을 잇는다. 주자 이름은 수비수 아래에 따로 둔다.
	void Defense(int32 X, int32 Y, int32 W, int32 H, uint32 Color)
	{
		auto Line = [&](double A, double C, double D, double E)
		{
			const double DX = (D - A) * W, DY = (E - C) * H;
			Box(X + FMath::RoundToInt(A * W), Y + FMath::RoundToInt(C * H),
				FMath::RoundToInt(FMath::Sqrt(DX * DX + DY * DY)) + 1, 4, Color);
			Items.Last().Angle = static_cast<float>(FMath::Atan2(DY, DX));
		};
		auto Arc = [](double V) { return 0.03 + 0.92 * (V - 0.5) * (V - 0.5); };
		for (int32 I = 0; I < 24; ++I)
		{
			const double U = 0.02 + I * 0.04;
			Line(U, Arc(U), U + 0.04, Arc(U + 0.04));
		}
		for (double Side : {-1., 1.})
		{
			Line(.5, .87, .5 + .48 * Side, Arc(.02));
			Line(.5, .38, .5 + .19 * Side, .625);
		}
		struct FSpot { Position Pos; int32 U, V; };
		const FSpot Spots[] = {{Position::CenterField,50,12},{Position::LeftField,21,21},{Position::RightField,79,21},
			{Position::Shortstop,29,37},{Position::SecondBase,71,37},{Position::ThirdBase,15,55},
			{Position::FirstBase,85,55},{Position::Pitcher,50,66},{Position::Catcher,50,93}};
		for (const auto& S : Spots)
		{
			PlayerId Id;
			if (S.Pos == Position::Pitcher) Id = G.Pitcher;
			else for (int32 J = 0; J < 9; ++J)
				if (T.Spot[Field][J] == S.Pos) Id = T.Order[Field][J];
			Text(X + (S.U - 15) * W / 100, Y + (S.V - 5) * H / 100, W * 3 / 10, H / 10, G.Name(Id), 28);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			if (!B.Bases[I].IsValid()) continue;
			const int32 L = X + (69 - I * 19) * W / 100, Top = Y + (I == 1 ? 38 : 63) * H / 100;
			Text(L - 15, Top - 15, 30, 30, TEXT("●"), 20, Gold);
			Text(L - W / 7, Top + 10, W * 2 / 7, H / 11, G.Name(B.Bases[I]), 24, Gold);
		}
	}

	void Today(int32 X, int32 Y, int32 W, int32 H)
	{
		const auto* Results = T.Today.Find(B.Batter.value);
		if (!G.Valid(B.Batter)) return;
		if (!Results || Results->IsEmpty())
		{
			Text(X, Y, W, H, TEXT("첫 타석"), H / 2);
			return;
		}
		const int32 Count = FMath::Min(6, Results->Num());
		for (int32 I = 0; I < Count; ++I)
			Text(X + W * I / Count, Y, W / Count, H, (*Results)[Results->Num() - Count + I], H / 2);
	}

	void BatStats(int32 X, int32 Y, int32 W, int32 H, int32 Cols)
	{
		const auto* S = G.Stats.Find(B.Batter.value);
		if (!S || !S->pa)
		{
			Text(X, Y, W, H, G.Club[Bat], 50);
			return;
		}
		const TCHAR* Keys[] = {TEXT("안타"), TEXT("홈런"), TEXT("타점"), TEXT("득점"), TEXT("도루"),
			TEXT("타수"), TEXT("타율"), TEXT("출루율"), TEXT("장타율"), TEXT("OPS")};
		const FString V[] = {N(S->h), N(S->hr), N(S->rbi), N(S->r), N(S->sb), N(S->ab),
			Rate(S->Avg()), Rate(S->Obp()), Rate(S->Slg()), Rate(S->Ops())};
		// 고척은 세 칸씩 세 묶음으로 타수를 제외한 아홉 항목을 표시한다.
		const int32 Cell = W / Cols, Row = H / (Cols == 3 ? 3 : 2);
		for (int32 I = 0; I < (Cols == 3 ? 9 : 10); ++I)
		{
			const int32 Index = Cols == 3 && I >= 5 ? I + 1 : I;
			const int32 L = X + (I % Cols) * Cell, Top = Y + I / Cols * Row;
			Box(L, Top, Cell - 2, Row / 3, Cols == 3 ? 0x8F0C41 : Red);
			Text(L, Top, Cell, Row / 3, Keys[Index], 25);
			Text(L, Top + Row / 3, Cell, Row * 2 / 3, V[Index], 37);
		}
	}

	void PitchStats(int32 X, int32 Y, int32 W, int32 Row)
	{
		const int32 Values[] = {T.T[Field], T.Balls[Field], T.Strikes[Field], T.K[Field]};
		const TCHAR* Labels[] = {TEXT("투구 수"), TEXT("볼"), TEXT("스트라이크"), TEXT("삼진")};
		for (int32 J = 0; J < 4; ++J)
		{
			const int32 Top = Y + J * Row;
			Box(X, Top, W, Row - 3, 0x100B19, nullptr, .75f);
			Text(X, Top, W * 2 / 3, Row, Labels[J], Row / 2);
			Text(X + W * 2 / 3, Top, W / 3, Row, N(Values[J]), Row * 2 / 3, Gold);
		}
	}

	void ShowCounts(int32 X, int32 W, bool Big)
	{
		const TCHAR* Keys[] = {TEXT("BALL"), TEXT("STRIKE"), TEXT("OUT"), TEXT("SPEED")};
		const TCHAR* Calls[] = {TEXT("H"), TEXT("E"), TEXT("FC")};
		const int32 Values[] = {B.Balls, B.Strikes, B.Outs};
		const int32 Cell = W / 4;
		for (int32 I = Big ? -1 : 0; I < 3; ++I)
		{
			const int32 L = X + (I + int32(Big)) * Cell;
			if (Big)
			{
				Box(L, 717, Cell - 3, 55, I < 0 ? Red : Lights[I]);
				Text(L, 717, Cell, 55, Keys[I < 0 ? 3 : I], 33, I == 1 ? 0x160F06 : WhiteInk);
			}
			else
			{
				Text(L, 717, Cell, 55, FString::Chr(TEXT("BSO")[I]), 37, Lights[I]);
				Text(X + Cell * 3, 717 + I * 60, Cell, 60, Calls[I], 33,
					T.Decision == I && T.LastThrower == G.Pitcher ? Gold : 0x656879);
			}
			Text(L, 772, Cell, 118, I < 0 ? G.Speed() : N(Values[I]), 79);
		}
	}

	void DomeSide(bool Left)
	{
		Box(0, 0, 2032, 900, 0x2A2830);
		Order(0, 0, 436, 54, false, true);
		if (Left)
		{
			Text(1580, 12, 452, 72, G.Club[Field] + TEXT("  수비 위치"), 36);
			Defense(1584, 90, 440, 575, WhiteInk);
		}
		else Order(1, 1596, 436, 54, false, true);

		Box(448, 12, 608, 454, 0x413A48);
		LogoAt(Bat, 498, 42, 508, 394);
		Box(448, 466, 608, 91, 0xF050C8);
		Today(448, 466, 608, 91);
		Box(448, 557, 608, 121, Pink);
		Text(448, 557, 608, 121, Title(B.Batter), 71);
		Box(1068, 12, 510, 666, Pink);
		Text(1078, 18, 334, 85, TEXT("시즌 기록"), 43, 0xFFAC42);
		LogoAt(1, 1412, 16, 154, 80);
		BatStats(1076, 110, 494, 455, 3);
		Box(1068, 566, 510, 112, 0x211F29);
		const int32 Values[] = {B.Balls, B.Strikes, B.Outs};
		for (int32 I = 0; I < 3; ++I)
		{
			const int32 L = 1074 + I * 168;
			Text(L, 568, 168, 44, FString::Chr(TEXT("BSO")[I]), 29);
			for (int32 J = 0; J < (I ? 2 : 3); ++J)
				Text(L + (I ? 30 : 6) + J * 52, 612, 52, 60, TEXT("●"), 36, J < Values[I] ? Lights[I] : 0x484353);
		}
		Box(0, 688, 2032, 156, 0x9A98C0);
		Score(0, 688, 2032, 52, 12);
		Text(0, 844, 800, 56, TEXT("P   ") + Title(G.Pitcher), 32);
		Text(800, 844, 550, 56, TEXT("투구 수   ") + N(T.T[Field]), 32);
		if (!G.Speed().IsEmpty()) Text(1350, 844, 680, 56, G.Speed() + TEXT(" km/h"), 34, Gold);
	}

	void BigBoard()
	{
		Box(0, 0, 3177, 900, 0x0C070B);
		for (int32 X = 0; X < 3177; X += 12)
		{
			const int32 Y = 180 + FMath::RoundToInt(136.f * FMath::Sin(.004f * X));
			Box(X, Y, 12, 282, 0xA00A1E, nullptr, .46f);
			Box(X, Y + 290, 12, 8, Red, nullptr, .6f);
			Box(X, 784 - Y / 3, 12, 70, 0xA00A1E, nullptr, .38f);
		}
		const int32 X = Bat ? 0 : 2446, W = Bat ? 826 : 731;
		Order(Bat, Bat ? 2446 : 0, Bat ? 731 : 826, 63, true, false);
		LogoAt(Field, X, 5, W, 84);
		Box(X, 96, W, 44, Red);
		const int32 Col = W * 39 / 100;
		Text(X, 96, Col, 44, TEXT("시즌 기록"), 25);
		Text(X + Col, 96, W - Col, 44, TEXT("수비 포지션 / 주자"), 25);
		Defense(X + Col, 157, W - Col, 535, Red);
		const auto& P = G.Arm;
		if (P.bf || P.g || P.outs)
		{
			const TCHAR* Labels[] = {TEXT("경기"), TEXT("승 / 패"), TEXT("홀드 / 세이브"), TEXT("평균자책점"), TEXT("삼진"), TEXT("이닝"), TEXT("WHIP")};
			const FString V[] = {N(P.g), N(P.w) + TEXT("/") + N(P.l), N(P.hld) + TEXT("/") + N(P.sv),
				P.outs ? FString::Printf(TEXT("%.2f"), P.Era()) : FString(), N(P.so), KbuToFString(P.IpText()),
				P.outs ? FString::Printf(TEXT("%.2f"), P.Whip()) : FString()};
			for (int32 I = 0; I < 7; ++I)
			{
				Text(X, 148 + I * 79, Col / 2, 79, Labels[I], 25);
				Text(X + Col / 2, 148 + I * 79, Col / 2, 79, V[I], 32);
			}
		}
		else LogoAt(Field, X, 240, Col, 270);
		ShowCounts(X, W, true);
		LogoAt(1, 1500, 60, 508, 510);
		LogoAt(0, 844, 42, 210, 212);
		Text(1054, 30, 410, 68, G.Club[0], 34);
		Text(1054, 102, 410, 104, Title(Bat ? G.Pitcher : B.Batter), 56);
		Text(2028, 18, 405, 115, Title(Bat ? B.Batter : G.Pitcher), 60);
		if (Bat)
		{
			PitchStats(842, 304, 622, 78);
			Text(2028, 134, 405, 56, TEXT("SEASON"), 34, Gold);
			BatStats(2028, 192, 405, 334, 5);
			Today(2028, 538, 405, 76);
		}
		else
		{
			Today(1054, 212, 410, 72);
			BatStats(842, 310, 622, 310, 5);
			Box(2028, 150, 405, 56, Red);
			Text(2028, 150, 405, 56, TEXT("TODAY"), 34);
			PitchStats(2028, 210, 405, 94);
		}
		Box(830, 635, 1610, 262, 0x170F17);
		Score(830, 635, 1610, 87, 11);
	}

	void MainBoard()
	{
		Box(0, 0, 2800, 900, 0x0B0F1B);
		Order(0, 0, 476, 60, false, false);
		Today(0, 700, 476, 80);
		Text(0, 790, 476, 90, Title(B.Batter), 45);
		Box(486, 0, 1716, 900, 0x17223B);
		LogoAt(Bat, 546, 160, 660, 580);
		Text(1265, 30, 915, 164, G.Club[Bat], 92, Gold);
		Text(1265, 201, 915, 172, Title(B.Batter), 109);
		BatStats(1265, 400, 915, 348, 5);
		Text(1265, 768, 915, 108, TEXT("P   ") + Title(G.Pitcher) + TEXT("     ") + N(T.T[Field]) + TEXT("구"), 48);
		if (Bat || (!T.Pitches && B.Inning == 1)) Order(1, 2212, 588, 63, false, false);
		else
		{
			LogoAt(1, 2212, 4, 588, 76);
			Defense(2212, 84, 588, 470, WhiteInk);
			Box(2212, 563, 588, 48, Red);
			Text(2212, 563, 588, 48, TEXT("NEXT"), 30);
			int32 Next = T.Next[Bat];
			for (int32 I = 0; I < 9; ++I)
				if (B.Batter.IsValid() && T.Order[Bat][I] == B.Batter) Next = (I + 1) % 9;
			for (int32 I = 0; I < 3; ++I)
				Text(2212 + I * 196, 615, 196, 95, G.Name(T.Order[Bat][(Next + I) % 9]), 40);
		}
		ShowCounts(2212, 588, false);
	}

	void Draw(EFace Part, const FString& Clock)
	{
		switch (Part)
		{
		case EFace::Center:
			Box(0, 0, 1440, 900, G.AwayColor);
			Box(1440, 0, 1440, 900, 0xC8205A);
			for (int32 I = 0; I < 2; ++I)
			{
				LogoAt(I, 1440 * I + 206, 70, 1028, 618);
				Box(1440 * I + 520, 754, 400, 15, WhiteInk);
			}
			Text(1200, 216, 480, 470, TEXT("VS"), 244, WhiteInk, EType::Slogan);
			break;
		case EFace::Left:
		case EFace::Right:
			DomeSide(Part == EFace::Left);
			break;
		case EFace::Big:
			BigBoard();
			break;
		case EFace::Main:
			MainBoard();
			break;
		case EFace::Strip:
			Box(0, 0, 2700, 150, 0x0B0F1B);
			Score(0, 0, 2016, 50, 9, true);
			Text(2016, 0, 340, 48, TEXT("SPEED  km/h"), 30);
			Text(2016, 48, 340, 102, G.Speed(), 76);
			Text(2356, 0, 344, 48, TEXT("TIME"), 30);
			Text(2356, 48, 344, 102, Clock, 76);
			break;
		case EFace::Lower:
			Box(0, 0, 1600, 340, 0x10162A);
			LogoAt(Field, 16, 10, 344, 320);
			Text(360, 34, 620, 86, TEXT("PITCHER"), 55, Gold);
			Text(360, 120, 620, 200, Title(G.Pitcher), 102);
			PitchStats(996, 10, 590, 80);
			break;
		default:
		{
			const int32 Team = Part == EFace::Hitter ? Bat : Field;
			Box(0, 0, 770, 800, 0xE2E4EE);
			LogoAt(Team, 70, 40, 630, 552);
			Box(0, 632, 770, 168, 0x0B0F1B, nullptr, .92f);
			Box(0, 632, 770, 9, Red);
			Text(0, 641, 770, 159, Title(Team == Bat ? B.Batter : G.Pitcher), 89);
			break;
		}
		}
	}
};

class SParkBoard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SParkBoard) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, UKbuSession* Live, TSharedRef<FGame> Shared, EFace Part, FVector2D Pixels)
	{
		Session = Live;
		Game = Shared;
		Surface = Part;
		Desired = Pixels;
		SetCanTick(false);
		ForceVolatile(true);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return Desired; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle&, bool) const override
	{
		if (!Session.IsValid() || !Game->Update(Session.Get())) return Layer + 1;
		const FString Clock = Surface == EFace::Strip ? FDateTime::Now().ToString(TEXT("%H:%M")) : FString();
		if (Revision != Game->Revision || Time != Clock)
		{
			Revision = Game->Revision;
			Time = Clock;
			FLayout Layout(*Game);
			Layout.Draw(Surface, Clock);
			Panel.Items = MoveTemp(Layout.Items);
		}
		return Panel.Paint(Geo, Out, Layer);
	}

private:
	TWeakObjectPtr<UKbuSession> Session;
	TSharedPtr<FGame> Game;
	EFace Surface = EFace::Main;
	FVector2D Desired = FVector2D::ZeroVector;
	mutable int32 Revision = -1;
	mutable FString Time;
	mutable KbuBoardPanel::FPanel Panel;
};
}

void SetupKbuParkBoards(int32 Kind, UKbuSession* Session, UWidgetComponent* Main,
	TArray<TObjectPtr<UWidgetComponent>>& Extras, bool bNight, void (*FitBoard)(UWidgetComponent*))
{
	using namespace KbuParkBoards;
	const auto Shared = MakeShared<FGame>();
	const float Gain = bNight ? 2.45f : 1.28f;
	auto Add = [&](EFace Part, FVector Center, double Yaw, int32 W, int32 H, double Scale)
	{
		const bool Primary = Part == EFace::Main || Part == EFace::Center || Part == EFace::Big;
		UWidgetComponent* Screen = Main;
		if (!Primary)
		{
			Screen = NewObject<UWidgetComponent>(Main->GetOwner());
			Extras.Add(Screen);
			Screen->SetupAttachment(Main->GetAttachParent());
			Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Screen->SetBlendMode(EWidgetBlendMode::Opaque);
			Screen->SetRedrawTime(0.25f);
			Screen->SetWindowFocusable(false);
		}
		const FRotator Rotation(0, Yaw, 0);
		if (Kind == 7) Center += Rotation.Vector() * 5.0;
		Screen->SetRelativeLocationAndRotation(Center, Rotation);
		Screen->SetDrawSize(FVector2D(W, H));
		Screen->SetRelativeScale3D(FVector(Scale));
		// 가느다란 이닝 줄과 보조 화면은 원래 해상도를 유지한다.
		if (Kind != 7) FitBoard(Screen);
		if (!Primary) Screen->RegisterComponent();
		Screen->SetTintColorAndOpacity(FLinearColor(Gain, Gain, Gain, 1.f));
		Screen->SetSlateWidget(SNew(SParkBoard, Session, Shared, Part, Screen->GetDrawSize()));
	};
	if (Kind == 6)
	{
		Add(EFace::Center, FVector(13100, 0, 2600), 180, 1920, 600, 1.25);
		Add(EFace::Left, FVector(9844.7, -5119.9, 2200), 131.409, 2100, 930, 4.0 / 3);
		Add(EFace::Right, FVector(9844.7, 5119.9, 2200), -131.409, 2100, 930, 4.0 / 3);
	}
	else if (Kind == 3)
	{
		Add(EFace::Big, FVector(13910, 0, 2908), 180, 3170, 898, 2);
	}
	else
	{
		Add(EFace::Main, FVector(12538, 3360, 1690), -165, 2800, 900, 1);
		Add(EFace::Strip, FVector(12538, 3360, 2305), -165, 2700, 150, 1);
		Add(EFace::Lower, FVector(12538, 3360, 958), -165, 1600, 340, 1);
		Add(EFace::Hitter, FVector(11062, -5879, 1577), 137.125, 770, 800, 1);
		Add(EFace::Thrower, FVector(11062, 5879, 1577), -137.125, 770, 800, 1);
	}
}
